module omui.ui.text_grid;

import std;
import omui.core;
import omui.view;
import omui.ui.base;
import mlibs.text;
import mlibs.unicode;
import mrender.vector;
import mrender.text;
import mrender.cells;

namespace omui {

namespace {

using cells::Cell;
using cells::Cursor;
using cells::CursorShape;
using cells::Place;
using cells::Rows;
using cells::Selection;

// The node of the rows, all of them high, in the view that scrolls it: nothing of its own to whoever reads the tree.
struct TextGridRows {
    static constexpr std::string_view name = "text_grid_rows";
    static constexpr Role             role = Role::none;
    static constexpr std::string_view cursor = "text";

    TextGrid* grid = nullptr;

    void mount(Services&, NodeId node) { grid->place(node); }
    Size measure(MeasureContext&, std::optional<float> width, std::optional<float>, mlibs::layout::Available across, mlibs::layout::Available) {
        return grid->measure_rows(width, across);
    }
    void paint(PaintContext& ctx) const { grid->paint_rows(ctx); }
    bool on_event(EventContext& ctx, const InputEvent& e) {
        if (const auto* pointer = std::get_if<PointerEvent>(&e)) return grid->on_pointer(ctx, *pointer);
        if (const auto* wheel = std::get_if<WheelEvent>(&e)) return grid->on_wheel(ctx, *wheel);
        return false;
    }
};

Value list_of(Modifiers mods) {
    const Value event = to_value(InputEvent(KeyEvent{.mods = mods}));
    const Value* held = event.get("mods");
    return held ? *held : Value(Value::List{});
}

std::vector<std::string> names_of(Modifiers mods) {
    std::vector<std::string> names;
    const Value              held = list_of(mods);
    if (const Value::List* each = held.list())
        for (const Value& name : *each) names.emplace_back(name.as_string());
    return names;
}

// Black or white, whichever reads on a colour.
Color reads_on(Color ground) { return 0.299f * ground.r + 0.587f * ground.g + 0.114f * ground.b > 0.55f ? Color::black() : Color::white(); }

std::optional<Place> place_of(const Value& said) {
    const Value::List* two = said.list();
    if (!two || two->size() != 2 || !(*two)[0].is_number() || !(*two)[1].is_number()) return std::nullopt;
    return Place{(*two)[0].as_int(), static_cast<int>((*two)[1].as_int())};
}

Value value_of(Place place) { return Value(Value::List{Value(place.row), Value(place.column)}); }

// The one character a grapheme is, none where it is more.
std::optional<char32_t> only_character(std::string_view text) {
    if (text.empty()) return std::nullopt;
    const auto [character, length] = mlibs::unicode::decode(text, 0);
    return length == text.size() ? std::optional(character) : std::nullopt;
}

}  // namespace

// ── its rows, and what they are measured by ──

void TextGrid::use(std::shared_ptr<const cells::Source> source) {
    source_ = std::move(source);
    if (attached()) changed();
}

void TextGrid::mounted() {
    changed();
    // The window's focus is half of it: a cursor nothing goes to is an outline.
    window_ = Watch([this, first = true]() mutable {
        (void)window().is_active.get();
        if (!std::exchange(first, false)) untracked([this] { blink(), services().invalidate_paint(node()); });
    });
}

bool TextGrid::typed_here() const { return focused_ && window().active(); }

void TextGrid::prop_changed(TextGridProp p) {
    if (!attached()) return;
    switch (p) {
        case TextGridProp::revision: changed(); return;
        case TextGridProp::family:
        case TextGridProp::size:
        case TextGridProp::line_height:
            stale_ = true;
            if (rows_) services().invalidate_layout(rows_);
            break;
        case TextGridProp::takes_input:
            composing_.clear();
            blink();
            break;
        default: break;
    }
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

void TextGrid::changed() {
    const Rows before = std::exchange(held_, source_ ? source_->rows() : Rows{});
    const bool another = before.count() > 0 && (held_.first >= before.end || held_.end <= before.first);
    if (another) {  // none of the rows there were
        at_end_ = true;
        choose({});
        if (drag_ && drag_->timer) services().cancel(drag_->timer);
        drag_.reset();
    } else if (!at_end_ && held_.first > before.first)  // rows let go above what is read: it stays where it is in view
        scroll(offset_ - static_cast<float>(held_.first - before.first) * cell_size().height);
    if (!chosen_.empty() && held_by(chosen_) != chosen_rows_) choose({});  // what was chosen is not there any more
    const std::optional<Cursor> cursor = source_ ? source_->cursor() : std::nullopt;
    const bool moved = cursor.has_value() != cursor_.has_value() || (cursor && !(cursor->at == cursor_->at));
    cursor_ = cursor;
    if (moved) blink();
    if (held_.count() != before.count() && rows_) services().invalidate_layout(rows_);
    if (at_end_ && props.follow) scroll(rows_height());  // now: the frame that shows the rows added is at them
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

std::uint64_t TextGrid::held_by(const Selection& chosen) const {
    std::uint64_t all = 0;
    if (!source_) return all;
    for (std::int64_t row = chosen.begin().row; row <= chosen.end().row; ++row)
        all = all * 1'000'003 + (held_.holds(row) ? source_->revision(row) + 1 : 0);
    return all;
}

void TextGrid::look(Services& services) const {
    const float         scale = services.pixel_scale();
    const std::uint64_t fonts = services.fonts().revision();
    const Theme&        theme = services.theme();
    if (!stale_ && scale == measure_.scale && fonts == measure_.fonts && &theme == measure_.theme) return;
    stale_ = false;
    const TextToken& code = theme.text_style("code");
    ink_ = theme.color("text");
    behind_ = theme.color("background");
    chosen_ground_ = theme.color("selection");
    Measure now;
    now.families = props.family.empty() ? code.families : std::vector{props.family};
    now.size = props.size > 0 ? static_cast<float>(props.size) : code.size;
    now.scale = scale;
    now.fonts = fonts;
    now.theme = &theme;
    const mlibs::text::Shaper* shaper = services.fonts().shaper();
    now.characters = shaper && shaper->name == mlibs::text::cells::shaper().name;
    mlibs::text::ParagraphStyle style;
    style.style.families = now.families;
    style.style.size = now.size;
    style.style.line_height = static_cast<float>(props.line_height);
    style.wrap = false;
    mlibs::text::Paragraph paragraph(services.fonts(), "0", std::move(style));
    paragraph.layout(std::numeric_limits<float>::infinity());
    const mlibs::text::Line& line = paragraph.lines().front();
    if (now.characters) {
        now.width = line.width, now.height = line.height, now.baseline = line.baseline;
    } else {
        // Whole pixels of the display, so that every column and every row is as wide and as high as the next.
        const auto to_pixels = [&](float length) { return std::max(1.0f, std::round(length * scale)) / scale; };
        now.width = to_pixels(line.width);
        now.height = to_pixels(now.size * static_cast<float>(props.line_height));
        const mlibs::text::Metrics font = line.runs.empty() ? mlibs::text::Metrics{.ascent = line.ascent, .descent = line.descent}
                                                            : services.fonts().metrics(line.runs.front().font, now.size);
        now.baseline = std::round(((now.height - font.ascent - font.descent) / 2 + font.ascent) * scale) / scale;
        now.line = std::max(1, static_cast<int>(std::lround(now.size * scale / 14)));
        now.underline = to_pixels(std::max(font.underline_offset, static_cast<float>(now.line) / scale));
        now.strike = to_pixels(font.x_height > 0 ? font.x_height / 2 : now.size * 0.28f);
    }
    const bool other = now.width != measure_.width || now.height != measure_.height;
    measure_ = std::move(now);
    for (auto& each : shaped_) each.clear();
    for (Drawn& each : drawn_) each.row = -1;
    if (other && rows_) services.invalidate_layout(rows_);
}

Size TextGrid::cell_size() const {
    if (attached()) look(services());
    return {measure_.width, measure_.height};
}

NodeId TextGrid::view() const { return rows_ ? services().parent(rows_) : NodeId{}; }

float TextGrid::rows_height() const { return static_cast<float>(held_.count()) * measure_.height + rest_; }

Rect TextGrid::rows_box() const { return rows_ ? services().bounds(rows_) : Rect{}; }

Size TextGrid::measure_rows(std::optional<float> width, mlibs::layout::Available available) const {
    look(services());
    return {width ? *width : available.is_definite() ? available.value : static_cast<float>(source_ ? source_->columns() : 0) * measure_.width, rows_height()};
}

std::pair<std::int64_t, int> TextGrid::in_view() const {
    if (!attached() || !rows_) return {held_.first, 0};
    const Size cell = cell_size();
    const float high = services().bounds(view()).height;
    return {held_.first + static_cast<std::int64_t>(std::floor(offset_ / cell.height + 0.001f)), std::max(0, static_cast<int>(std::floor(high / cell.height + 0.001f)))};
}

Place TextGrid::cell_at(Point window) const {
    const Rect box = rows_box();
    return cell({window.x - box.x, window.y - box.y});
}

Place TextGrid::cell(Point at) const {
    const Size size = cell_size();
    const int  columns = source_ ? source_->columns() : 0;
    return {std::clamp(held_.first + static_cast<std::int64_t>(std::floor(at.y / size.height)), held_.first, std::max(held_.first, held_.end - 1)),
            std::clamp(static_cast<int>(std::floor(at.x / size.width)), 0, std::max(0, columns - 1))};
}

Place TextGrid::edge(Point at) const {
    const Size size = cell_size();
    const int  columns = source_ ? source_->columns() : 0;
    const auto row = held_.first + static_cast<std::int64_t>(std::floor(at.y / size.height));
    if (row < held_.first) return {held_.first, 0};
    if (row >= held_.end) return {std::max(held_.first, held_.end - 1), columns};
    return {row, std::clamp(static_cast<int>(std::lround(at.x / size.width)), 0, columns)};
}

Rect TextGrid::box_of(Place place) const {
    const Rect box = rows_box();
    const Size cell = cell_size();
    return {box.x + static_cast<float>(place.column) * cell.width, box.y + static_cast<float>(place.row - held_.first) * cell.height, cell.width, cell.height};
}

// ── where it is in its rows ──

void TextGrid::style(const Theme&, mlibs::layout::Style& s) const {
    s.direction = mlibs::layout::Direction::column;
    s.overflow_x = s.overflow_y = mlibs::layout::Overflow::clip;  // as small as the room there is: its rows scroll
}

std::vector<Element> TextGrid::compose() {
    Element rows;
    rows.type = &component_type<TextGridRows>();
    rows.id = "rows";
    rows.configure = [this](void* made) { static_cast<TextGridRows*>(made)->grid = this; };
    std::vector<Element> inside;
    inside.push_back(std::move(rows));
    Element view = omui::scroll({.id = "view", .grow = 1.0f}, std::move(inside));
    view.on("scrolled", [this](const Value& to) {
        if (const Value* y = to.get("y")) moved(y->as_double());
    });
    std::vector<Element> all;
    all.push_back(std::move(view));
    return all;
}

void TextGrid::moved(double y) {
    offset_ = static_cast<float>(y);
    // Of what is laid out: the rows' own height may be another already, until the next frame.
    at_end_ = offset_ >= services().content_size(view()).height - services().bounds(view()).height - 1;
    services().invalidate_semantics(node());
}

void TextGrid::scroll(float to) {
    const NodeId view = this->view();
    if (!view) return;
    const float end = std::max(0.0f, rows_height() - services().bounds(view).height);
    to = std::clamp(to, 0.0f, end);
    at_end_ = to >= end - 1;
    if (to == offset_) return;
    offset_ = to;
    services().set(view, "y", Value(static_cast<double>(to)));
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

void TextGrid::show(std::int64_t row) {
    const float top = static_cast<float>(row - held_.first) * measure_.height, high = services().bounds(view()).height;
    if (top < offset_) scroll(top);
    else if (top + measure_.height > offset_ + high) scroll(top + measure_.height - high);
}

void TextGrid::laid_out() {
    if (!attached() || !rows_) return;
    look(services());
    const Rect in = services().bounds(view());
    if (in.width <= 0 || in.height <= 0) return;
    // What is left of the view under its whole rows is left under the last of them: at the end the first is whole.
    if (const float rest = std::max(0.0f, in.height - std::floor(in.height / measure_.height + 0.001f) * measure_.height); rest != rest_) {
        rest_ = rest;
        services().invalidate_layout(rows_);
    }
    const float end = std::max(0.0f, rows_height() - in.height);
    if (at_end_ && props.follow) scroll(end);
    else if (offset_ > end) scroll(end);
    const std::pair room{std::max(1, static_cast<int>(std::floor(in.width / measure_.width + 0.001f))), std::max(1, static_cast<int>(std::floor(in.height / measure_.height + 0.001f)))};
    if (room == room_) return;
    room_ = room;
    emit_resized(room.first, room.second);
}

// ── drawing ──

const TextGrid::Shaped& TextGrid::shaped(std::string_view text, std::uint8_t style, int columns) const {
    const bool bold = style & cells::style::bold, italic = style & cells::style::italic;
    auto&      kept = shaped_[(bold ? 1u : 0u) | (italic ? 2u : 0u) | (columns > 1 ? 4u : 0u)];
    if (const auto it = kept.find(text); it != kept.end()) return it->second;
    if (kept.size() > 20'000) kept.clear();  // a text of everything there is: begun again rather than kept
    Shaped made;
    if (text != " ") {
        mlibs::text::ParagraphStyle how;
        how.style.families = measure_.families;
        how.style.size = measure_.size;
        how.style.weight = bold ? 700.0f : how.style.weight;
        how.style.slant = italic ? mlibs::text::Slant::italic : mlibs::text::Slant::normal;
        how.wrap = false;
        mlibs::text::Paragraph paragraph(services().fonts(), std::string(text), std::move(how));
        paragraph.layout(std::numeric_limits<float>::infinity());
        const mlibs::text::Line& line = paragraph.lines().front();
        // Another font's glyph may be wider than its cells: taken in to them; one that is narrower stands in their middle.
        const float room = static_cast<float>(columns) * measure_.width, wide = line.width;
        const float fit = !measure_.characters && wide > room * 1.02f ? room / wide : 1;
        const float before = !measure_.characters && room - wide * fit > 1 ? (room - wide * fit) / 2 : 0;
        for (const mlibs::text::GlyphRun& run : line.runs)
            for (const mlibs::text::Glyph& glyph : run.glyphs)
                made.push_back({mrender::text::font(run.font), run.size * fit, glyph.id, {before + glyph.position.x * fit, (glyph.position.y - line.baseline) * fit}, std::nullopt});
    }
    return kept.emplace(std::string(text), std::move(made)).first->second;
}

TextGrid::Look TextGrid::look_of(const Cell& cell) const {
    const Look look{cell.foreground.a > 0 ? cell.foreground : ink_, cell.background};
    return cell.style & cells::style::inverse ? Look{look.ground.a > 0 ? look.ground : behind_, look.ink} : look;
}

void TextGrid::draw_cells(mrender::DisplayList& list, std::span<const Cell> row, std::pair<int, int> chosen, std::optional<Color> ink) const {
    const auto  count = static_cast<int>(row.size());
    const float width = measure_.width, height = measure_.height, thin = static_cast<float>(measure_.line) / measure_.scale;
    const auto  at = [&](int column) { return static_cast<float>(column) * width; };
    const auto  cell = [&](int column) -> const Cell& { return row[static_cast<std::size_t>(column)]; };
    const auto  ink_of = [&](const Cell& each) { return ink ? *ink : look_of(each).ink; };
    // Cells of one ground side by side are one rectangle; what is chosen lies over them, under the text.
    for (int begin = 0; begin < count && !ink;) {
        const Color ground = look_of(cell(begin)).ground;
        int         end = begin + 1;
        while (end < count && look_of(cell(end)).ground == ground) ++end;
        if (ground.a > 0) list.fill_rect({at(begin), 0, at(end) - at(begin), height}, ground, mrender::PixelAlign::device);
        begin = end;
    }
    if (chosen.first < chosen.second) list.fill_rect({at(chosen.first), 0, at(chosen.second) - at(chosen.first), height}, chosen_ground_, mrender::PixelAlign::device);
    std::size_t used = 0;
    for (int column = 0; column < count; ++column) {
        const Cell& each = cell(column);
        if (each.text.empty() || each.text == " ") continue;
        const Color color = ink_of(each);
        const int   columns = column + 1 < count && cell(column + 1).text.empty() ? 2 : 1;
        if (!measure_.characters)
            if (const auto character = only_character(each.text); character && cells::is_shape(*character)) {
                cells::draw_shape(list, *character, {at(column), 0, width, height}, measure_.scale, measure_.line, color);
                continue;
            }
        for (const Piece& piece : shaped(each.text, each.style, columns)) {
            const auto same = [&](const Run& run) { return run.font == piece.font && run.size == piece.size && run.color == color; };
            // The last few runs are looked through, not all: a row of a colour a cell is as many runs, found at once.
            constexpr std::size_t near = 8;
            std::size_t           run = used;
            const std::size_t     least = used > near ? used - near : 0;
            while (run > least && !same(runs_[run - 1])) --run;
            if (run == least) {
                if (used == runs_.size()) runs_.emplace_back();
                run = ++used;
                runs_[run - 1].font = piece.font, runs_[run - 1].size = piece.size, runs_[run - 1].color = color;
                runs_[run - 1].glyphs.clear();
            }
            const auto place = static_cast<std::uint32_t>(column);
            runs_[run - 1].glyphs.push_back({piece.glyph, {at(column) + piece.at.x, measure_.baseline + piece.at.y}, place, place, 0, 0});
        }
    }
    for (const Run& run : std::span(runs_).first(used)) list.draw_glyphs(run.font, run.size, {}, run.glyphs, mrender::Paint::solid(run.color));
    // Lines under and through the text: one for all the cells side by side that have it.
    for (const auto [bit, y] : {std::pair{cells::style::underline, measure_.baseline + measure_.underline}, std::pair{cells::style::strikethrough, measure_.baseline - measure_.strike}})
        for (int begin = 0; begin < count; ++begin) {
            if (!(cell(begin).style & bit)) continue;
            const Color color = ink_of(cell(begin));
            int         end = begin + 1;
            while (end < count && (cell(end).style & bit) && ink_of(cell(end)) == color) ++end;
            list.fill_rect({at(begin), std::min(y, height - thin), at(end) - at(begin), thin}, color, mrender::PixelAlign::device);
            begin = end - 1;
        }
}

TextGrid::Drawn& TextGrid::drawn(std::int64_t row) const {
    static std::atomic<std::uint64_t> numbers{0};
    Drawn&              kept = drawn_[static_cast<std::size_t>(row % static_cast<std::int64_t>(drawn_.size()))];
    const std::uint64_t revision = source_->revision(row);
    const int           columns = std::max(0, source_->columns());
    std::pair<int, int> chosen = chosen_.columns_of(row, columns);
    if (kept.row == row && kept.revision == revision && kept.chosen == chosen) return kept;
    cells_.assign(static_cast<std::size_t>(columns), cells::blank());
    source_->read(row, cells_);
    kept.row = row, kept.revision = revision, kept.chosen = chosen;
    if (kept.number == 0) kept.number = ++numbers;
    ++kept.times;
    ++made_;
    kept.list.clear();
    draw_cells(kept.list, cells_, cells::whole(cells_, chosen));
    return kept;
}

void TextGrid::paint_rows(PaintContext& ctx) const {
    if (!source_) return;
    look(ctx.services);
    const Rect  seen = ctx.services.bounds(view()), all = rows_box();
    const float height = measure_.height, top = std::max(0.0f, seen.y - all.y), high = seen.height;
    const auto  first = static_cast<std::int64_t>(std::floor(top / height + 0.001f));
    const auto  count = static_cast<std::size_t>(std::max(0.0f, std::ceil((top + high) / height - 0.001f) - static_cast<float>(first)));
    while (slots_.size() < count) slots_.push_back(std::to_string(slots_.size()));
    if (drawn_.size() < count + 1) {
        // Twice what is in view: a page gone back over is still there.
        drawn_.clear();
        drawn_.resize(count * 2 + 2);
    }
    // At rest between two pixels (a finger let go there), the whole of it is taken to the nearest: text stays sharp.
    const auto aside = [&](float window) { return std::round(window * measure_.scale) / measure_.scale - window; };
    const Point off{aside(all.x), aside(all.y + static_cast<float>(first) * height)};
    for (std::size_t slot = 0; slot < count; ++slot) {
        // A part for each place in view, held or not: a row added or scrolled in is that part's change, not the grid's.
        const std::int64_t row = held_.first + first + static_cast<std::int64_t>(slot);
        const float        y = static_cast<float>(first + static_cast<std::int64_t>(slot)) * height;
        ctx.part({.role = "row", .id = slots_[slot], .allocation = {0, y, ctx.size.width, height}}, [&] {
            if (!held_.holds(row)) return;
            const Drawn& kept = drawn(row);
            ctx.list.push_transform(Affine::translate(off.x, y + off.y));
            ctx.list.append(kept.list, kept.number, kept.times);
            if (cursor_ && cursor_->at.row == row) paint_cursor(ctx, *cursor_, y);
            ctx.list.pop_transform();
        });
    }
}

void TextGrid::paint_cursor(PaintContext& ctx, const Cursor& cursor, float top) const {
    const int columns = source_->columns();
    if (cursor.at.column < 0 || cursor.at.column >= columns) return;
    const float width = measure_.width, height = measure_.height, thin = static_cast<float>(measure_.line) / measure_.scale;
    const Color ink = cursor.color.value_or(ctx.theme.color("accent"));
    int         column = cursor.at.column;
    if (!composing_.empty()) {
        // What an input method is writing, over the cells from the cursor on, underlined: not text yet.
        Cell look = cells::blank();
        look.style = cells::style::underline;
        std::vector<Cell> writing = cells::cells_of(composing_, look);
        const int         begin = std::clamp(columns - static_cast<int>(writing.size()), 0, column);
        writing.resize(std::min(writing.size(), static_cast<std::size_t>(columns - begin)));
        const float       wide = static_cast<float>(writing.size()) * width;
        ctx.part({.role = "composing", .allocation = {static_cast<float>(begin) * width, top, wide, height}}, [&] {
            ctx.list.push_transform(Affine::translate(static_cast<float>(begin) * width, 0));
            ctx.list.fill_rect({0, 0, wide, height}, ctx.theme.color("surface"), mrender::PixelAlign::device);
            draw_cells(ctx.list, writing, {0, 0});
            ctx.list.pop_transform();
        });
        column = std::min(begin + static_cast<int>(writing.size()), columns - 1);
    }
    const bool  here = typed_here();
    const float level = here && cursor.blinks ? blink_.level() : 1;
    std::vector<Cell>& row = cells_;
    row.assign(static_cast<std::size_t>(columns), cells::blank());
    source_->read(cursor.at.row, row);
    const auto [begin, end] = cells::whole(row, {column, column + 1});
    const Rect cell{static_cast<float>(begin) * width, 0, static_cast<float>(end - begin) * width, height};
    ctx.part({.role = "cursor", .allocation = cell.offset({0, top})}, [&] {
        if (!here) {  // typing goes elsewhere: where it would go, in outline
            ctx.list.stroke_round_rect({cell.x + thin / 2, thin / 2, cell.width - thin, height - thin}, {}, thin, mrender::Paint::solid(ink), mrender::PixelAlign::device);
            return;
        }
        if (level <= 0) return;
        const Color shade = ink.with_alpha(ink.a * level);
        if (cursor.shape == CursorShape::bar) return ctx.list.fill_rect({cell.x, 0, 2 * thin, height}, shade, mrender::PixelAlign::device);
        if (cursor.shape == CursorShape::underline) return ctx.list.fill_rect({cell.x, height - 2 * thin, cell.width, 2 * thin}, shade, mrender::PixelAlign::device);
        ctx.list.fill_rect(cell, shade, mrender::PixelAlign::device);
        if (!composing_.empty()) return;
        // The character under it, in what reads on it: the nearer the cursor is whole, the more.
        const auto under = std::span(row).subspan(static_cast<std::size_t>(begin), static_cast<std::size_t>(end - begin));
        ctx.list.push_transform(Affine::translate(cell.x, 0));
        draw_cells(ctx.list, under, {0, 0}, parts::mix(look_of(under.front()).ink, reads_on(ink), level));
        ctx.list.pop_transform();
    });
}

void TextGrid::paint_over(PaintContext& ctx) const {
    if (ctx.state.focused && props.takes_input) {
        // An input method puts its candidates at the cursor.
        const Rect box = services().bounds(node());
        const Rect at = cursor_ ? box_of(cursor_->at) : Rect{box.x, box.bottom() - measure_.height, measure_.width, measure_.height};
        ctx.services.text_input(node(), at.offset({-box.x, -box.y}));
    }
    if (ctx.state.focused && ctx.state.focus_visible) parts::focus_ring(ctx, {0, 0, ctx.size.width, ctx.size.height}, CornerRadii{});
}

// ── the hand ──

void TextGrid::blink() {
    if (!attached()) return;
    if (typed_here() && cursor_ && cursor_->blinks) blink_.begin(services(), node());
    else blink_.stop();
}

bool TextGrid::grids(const KeyEvent& key) const {
    if (!key.mods.has(Modifier::shift) && !key.mods.has(Modifier::meta)) return false;
    for (const spec::KeyInfo& each : contract().keys)
        if (const auto chords = parse_chords(each.chord))
            if (std::ranges::any_of(*chords, [&](const Chord& chord) { return chord.matches(key.key, key.mods); })) return true;
    return false;
}

bool TextGrid::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* focus = std::get_if<FocusEvent>(&e)) {
        focused_ = focus->gained;
        if (!focused_) {
            composing_.clear();
            services().text_input(node(), std::nullopt);
        }
        blink();
        services().invalidate_paint(node());
        return false;
    }
    // A finger let go that scrolled nothing: a tap, which the view that scrolls leaves to what it is in.
    if (const auto* pointer = std::get_if<PointerEvent>(&e); pointer && pointer->type == PointerType::touch && pointer->kind == PointerKind::up && finger_) {
        const Finger finger = *std::exchange(finger_, std::nullopt);
        if ((services().now() - finger.since).count() < 0.4) ask(cell(finger.at));
        return false;
    }
    if (!props.takes_input) return false;
    if (const auto* key = std::get_if<KeyEvent>(&e)) {
        unwritten_ = false;
        if (grids(*key)) return false;
        const bool command = key->mods.has(Modifier::ctrl) || key->mods.has(Modifier::meta);
        const bool alone = key->mods.has(Modifier::alt) && !command && primary_modifier() != Modifier::meta;  // Alt writes nothing here: it is the chord, whatever a system gives as its text
        const bool writes = key->kind == KeyKind::down && !alone && (ctx.writes || (mlibs::input::writes(key->key) && !command));
        unwritten_ = alone && ctx.writes;
        if (key->kind == KeyKind::down) {
            if (props.follow) scroll(rows_height());
            blink();
        }
        emit_key(std::string(mlibs::input::name(key->key)), key->kind == KeyKind::down ? "down" : "up", names_of(key->mods), key->repeat, writes);
        return true;
    }
    if (const auto* text = std::get_if<TextEvent>(&e)) {
        if (std::exchange(unwritten_, false)) return true;
        composing_.clear();
        services().invalidate_paint(node());
        if (props.follow) scroll(rows_height());
        blink();
        emit_typed(text->text);
        return true;
    }
    if (const auto* writing = std::get_if<PreeditEvent>(&e)) {
        composing_ = writing->text;
        blink();
        services().invalidate_paint(node());
        return true;
    }
    return false;
}

void TextGrid::tell(std::string_view kind, std::string_view button, Point at, Modifiers mods, double turns) {
    const Place cell = this->cell(at);
    const auto  row = std::clamp(cell.row - in_view().first, std::int64_t{0}, static_cast<std::int64_t>(std::max(0, room_.second - 1)));
    emit_pointed(std::string(button), cell.column, std::string(kind), names_of(mods), static_cast<std::int32_t>(row), turns);
}

bool TextGrid::on_wheel(EventContext& ctx, const WheelEvent& e) {
    if (props.takes_pointer == TextGridTakesPointer::none || e.mods.has(Modifier::shift)) return false;
    tell("wheel", "", ctx.local, e.mods, e.delta.y / cell_size().height);
    return true;
}

void TextGrid::ask(Place at) {
    if (held_.holds(at.row)) emit_activated(at.column, at.row);
}

bool TextGrid::on_finger(EventContext& ctx, const PointerEvent& e) {
    switch (e.kind) {
        case PointerKind::down:
            finger_ = Finger{ctx.local, ctx.local, services().now()};
            services().capture_pointer(ctx.node);
            return true;
        case PointerKind::move: {
            if (!finger_) return false;
            const float gone = std::hypot(ctx.local.x - finger_->at.x, ctx.local.y - finger_->at.y);
            finger_->swipes = finger_->swipes || gone > 4;
            if (!finger_->swipes) return true;
            // The page follows the finger: up is on.
            tell("wheel", "", finger_->at, e.mods, (finger_->told.y - ctx.local.y) / cell_size().height);
            finger_->told = ctx.local;
            return true;
        }
        case PointerKind::up:
        case PointerKind::cancel: {
            if (!finger_) return false;
            const Finger finger = *std::exchange(finger_, std::nullopt);
            services().release_pointer();
            if (finger.swipes || e.kind == PointerKind::cancel || (services().now() - finger.since).count() >= 0.4) return true;
            if (props.takes_pointer != TextGridTakesPointer::all) return ask(cell(finger.at)), true;
            tell("down", "left", finger.at, e.mods);
            tell("up", "left", finger.at, e.mods);
            return true;
        }
        default: return false;
    }
}

bool TextGrid::on_pointer(EventContext& ctx, const PointerEvent& e) {
    const bool by_hand = e.type == PointerType::touch;
    if (by_hand && !drag_ && e.clicks < 2) {
        if (props.takes_pointer != TextGridTakesPointer::none) return on_finger(ctx, e);
        if (e.kind == PointerKind::down) finger_ = Finger{ctx.local, ctx.local, services().now()};
        return false;  // the view's it is in: it scrolls
    }
    if (props.takes_pointer == TextGridTakesPointer::all && !by_hand && !drag_ && !e.mods.has(Modifier::shift)) {
        const Value event = to_value(InputEvent(e));
        const Value* button = event.get("button");
        switch (e.kind) {
            case PointerKind::down:
                services().capture_pointer(ctx.node);
                tell("down", button ? button->as_string() : "", ctx.local, e.mods);
                return true;
            case PointerKind::up:
            case PointerKind::cancel:
                services().release_pointer();
                tell("up", button ? button->as_string() : "", ctx.local, e.mods);
                return true;
            case PointerKind::move: tell("move", "", ctx.local, e.mods); return true;
            default: return false;
        }
    }
    switch (e.kind) {
        case PointerKind::down: {
            // A finger tapped twice chooses as a mouse does.
            if (!source_ || held_.count() == 0 || (!by_hand && e.button != MouseButton::left)) return false;
            const int clicks = std::min<int>(e.clicks, 3);
            Selection of{edge(ctx.local), edge(ctx.local), e.mods.has(Modifier::alt)};
            if (clicks == 2) of = cells::word_at(*source_, cell(ctx.local));
            else if (clicks == 3) of = cells::line_at(*source_, cell(ctx.local).row);
            else if (e.mods.has(Modifier::shift) && !chosen_.empty()) of = {chosen_.from, chosen_.from, chosen_.block};
            drag_ = Drag{of, clicks, ctx.local, ctx.local, 0, clicks == 1 && !by_hand && e.mods.has(primary_modifier())};
            services().capture_pointer(ctx.node);
            if (clicks == 1 && !e.mods.has(Modifier::shift)) choose({});
            else drag_to(ctx.local);
            return true;
        }
        case PointerKind::move:
            if (!drag_) return false;
            drag_to(ctx.local);
            return true;
        case PointerKind::up:
        case PointerKind::cancel: {
            if (!drag_) return false;
            const Drag drag = *std::exchange(drag_, std::nullopt);
            if (drag.timer) services().cancel(drag.timer);
            services().release_pointer();
            if (drag.asks && e.kind == PointerKind::up && std::hypot(ctx.local.x - drag.pressed.x, ctx.local.y - drag.pressed.y) <= 4) ask(cell(drag.pressed));
            return true;
        }
        default: return false;
    }
}

void TextGrid::drag_to(Point at) {
    drag_->at = at;
    Selection to = drag_->of;
    if (drag_->clicks == 1) {
        to.to = edge(at);
    } else {
        // Whole words, whole lines: from the first of the one it began in and the one it is at to the last.
        const Place     cell = this->cell(at);
        const Selection here = drag_->clicks == 2 ? cells::word_at(*source_, cell) : cells::line_at(*source_, cell.row);
        const bool      back = here.begin() < drag_->of.begin();
        to.from = back ? drag_->of.end() : drag_->of.begin();
        to.to = back ? here.begin() : (drag_->of.end() < here.end() ? here.end() : drag_->of.end());
    }
    choose(to);
    // Past an edge it scrolls on, the faster the further, for as long as the hand is there.
    const float high = services().bounds(view()).height;
    const float past = at.y < offset_ ? at.y - offset_ : at.y > offset_ + high ? at.y - offset_ - high : 0;
    if (past == 0 || drag_->timer) return;
    drag_->timer = services().after(seconds(1.0 / 30), [this, past] {
        if (!drag_) return;
        drag_->timer = 0;
        const float before = offset_;
        scroll(offset_ + std::copysign(std::max(measure_.height / 2, std::abs(past) / 4), past));
        drag_to({drag_->at.x, drag_->at.y + offset_ - before});  // the hand is where it was, the rows are not
    });
}

void TextGrid::choose(const Selection& chosen) {
    if (chosen == chosen_ || (chosen.empty() && chosen_.empty())) {
        chosen_ = chosen;
        return;
    }
    chosen_ = chosen;
    chosen_rows_ = held_by(chosen_);
    emit_chosen(!chosen_.empty());
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

// ── what it can be asked ──

namespace {

constexpr std::int64_t most_rows = 2'000;  // of one answer: the rest asked for by their numbers

}  // namespace

ActResult TextGrid::read(ActContext&, const ReadArgs& args) {
    if (!source_) return ActResult::fail("the grid has no rows: its source is not given");
    const auto [first, count] = in_view();
    const std::int64_t from = std::clamp(args.from.is_null() ? first : args.from.as_int(), held_.first, held_.end);
    const std::int64_t asked = std::clamp(args.to.is_null() ? from + std::max(1, count) : args.to.as_int(), from, held_.end), to = std::min(asked, from + most_rows);
    std::string text;
    for (std::int64_t row = from; row < to; ++row) text += cells::text_of(*source_, row), text += '\n';
    return ActResult::done(Value{}.set("from", from).set("to", to).set("first", held_.first).set("end", held_.end).set("text", std::move(text)));
}

ActResult TextGrid::find(ActContext&, const FindArgs& args) {
    if (!source_) return ActResult::fail("the grid has no rows: its source is not given");
    const std::string sought = mlibs::unicode::lower(args.text.as_string());
    if (sought.empty()) return ActResult::fail("find needs a text");
    std::vector<Cell> row;
    for (std::int64_t at = std::max(held_.first, args.from.is_null() ? held_.first : args.from.as_int()); at < held_.end; ++at) {
        row.assign(static_cast<std::size_t>(std::max(0, source_->columns())), cells::blank());
        source_->read(at, row);
        std::string      text;
        std::vector<int> column_of;  // by byte
        for (std::size_t column = 0; column < row.size(); ++column) {
            text += mlibs::unicode::lower(row[column].text);
            column_of.resize(text.size(), static_cast<int>(column));
        }
        if (const std::size_t found = text.find(sought); found != std::string::npos) return ActResult::done(Value{}.set("row", at).set("column", column_of[found]));
    }
    return ActResult::done();
}

ActResult TextGrid::scroll_to(ActContext&, const Value& row) {
    if (row.is_number()) scroll(static_cast<float>(std::max(row.as_int(), held_.first) - held_.first) * cell_size().height);
    else if (row.as_string() == "end") scroll(rows_height());
    else return ActResult::fail("scroll_to takes a row's number, or `end`");
    return ActResult::done(Value(in_view().first));
}

ActResult TextGrid::scroll_by(ActContext&, const Value& rows) {
    const float page = static_cast<float>(std::max(1, in_view().second - 1));
    const float by = rows.is_number() ? static_cast<float>(rows.as_double()) : rows.as_string() == "page" ? page : rows.as_string() == "-page" ? -page : 0;
    if (by == 0 && !rows.is_number()) return ActResult::fail("scroll_by takes a number of rows, `page` or `-page`");
    scroll(offset_ + by * cell_size().height);
    return ActResult::done(Value(in_view().first));
}

ActResult TextGrid::select(ActContext&, const SelectArgs& args) {
    const std::optional<Place> from = place_of(args.from), to = place_of(args.to);
    if (!from || !to) return ActResult::fail("select takes two places, each [row, column]");
    const auto within = [&](Place place) { return Place{std::clamp(place.row, held_.first, std::max(held_.first, held_.end - 1)), std::clamp(place.column, 0, source_ ? source_->columns() : 0)}; };
    const Selection chosen{within(*from), within(*to), args.block.as_bool(false)};
    show(chosen.begin().row);  // whoever asks may look at it
    return choosing(chosen, Value(source_ ? cells::text_of(*source_, chosen) : std::string{}));
}

ActResult TextGrid::choosing(const Selection& chosen, Value answer) {
    const Selection before = chosen_;
    choose(chosen);
    if (before.empty()) return ActResult::done(std::move(answer)).undo_by("select_none");
    return ActResult::done(std::move(answer)).undo_by("select", Value{}.set("from", value_of(before.from)).set("to", value_of(before.to)).set("block", before.block));
}

ActResult TextGrid::select_all(ActContext&) {
    if (held_.count() == 0) return ActResult::fail("the grid has no rows");
    return choosing({{held_.first, 0}, {held_.end - 1, source_->columns()}});
}

ActResult TextGrid::select_none(ActContext&) { return choosing({}); }

bool TextGrid::takes_key(std::string_view action) const {
    if (action == "copy" || action == "select_none") return !chosen_.empty();
    return action != "paste" || props.takes_input;
}

ActResult TextGrid::copy(ActContext&) {
    if (chosen_.empty() || !source_) return ActResult::fail("nothing is chosen: select a range first");
    services().set_clipboard_text(cells::text_of(*source_, chosen_));
    return ActResult::done();
}

ActResult TextGrid::paste(ActContext&) {
    if (!props.takes_input) return ActResult::fail("its program takes no input");
    services().read_clipboard([this, there = std::weak_ptr(there_)](std::string text) {
        if (there.expired() || text.empty()) return;
        if (props.follow) scroll(rows_height());
        emit_pasted(std::move(text));
    });
    return ActResult::done();
}

void TextGrid::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    if (props.takes_input) node.role = Role::text_box;
    node.states.set(State::multiline);
    node.states.set(props.takes_input ? State::editable : State::readonly);
    node.origin = Origin::remote;  // a program's output: not the application's own words
    const auto [first, count] = in_view();
    node.value = Value{}
                     .set("columns", source_ ? source_->columns() : 0)
                     .set("first", held_.first)
                     .set("end", held_.end)
                     .set("top", first)
                     .set("rows", count);
    if (cursor_) node.value.set("cursor", value_of(cursor_->at));
    if (!chosen_.empty()) node.value.set("chosen", Value(Value::List{value_of(chosen_.begin()), value_of(chosen_.end())}));
}

std::optional<TextLayout> TextGrid::text_layout() const {
    if (!attached() || !rows_ || !source_) return std::nullopt;
    TextLayout out;
    const auto [first, count] = in_view();
    std::vector<Cell> row;
    std::size_t       graphemes = 0, last = 0;
    const std::int64_t end = std::min(held_.end, first + count + 1);
    for (std::int64_t at = first; at < end; ++at) {
        row.assign(static_cast<std::size_t>(std::max(0, source_->columns())), cells::blank());
        source_->read(at, row);
        std::size_t used = row.size();
        const bool  cursor_here = cursor_ && cursor_->at.row == at;
        while (used > 0 && row[used - 1].text == " " && !(cursor_here && static_cast<int>(used) <= cursor_->at.column)) --used;
        TextLine line;
        line.begin = out.text.size();
        const Rect box = box_of({at, 0});
        bool       word = false;
        for (std::size_t column = 0; column < used; ++column) {
            const std::string& text = row[column].text;
            if (cursor_here && static_cast<int>(column) <= cursor_->at.column) last = graphemes;
            if (text.empty()) continue;  // the rest of a wide one
            // Assistive technology counts a line's graphemes and a grapheme's bytes in an octet.
            if (line.lengths.size() == 255 || text.size() > 255) break;
            if (text != " " && !word) line.word_starts.push_back(static_cast<std::uint8_t>(line.lengths.size()));
            word = text != " ";
            out.text += text;
            line.lengths.push_back(static_cast<std::uint8_t>(text.size()));
            line.positions.push_back(static_cast<float>(column) * box.width);
            line.widths.push_back(column + 1 < row.size() && row[column + 1].text.empty() ? 2 * box.width : box.width);
            ++graphemes;
        }
        if (cursor_here && static_cast<int>(used) <= cursor_->at.column) last = graphemes;
        if (at + 1 < end && line.lengths.size() < 255) {
            out.text += '\n';
            line.lengths.push_back(1);
            line.positions.push_back(static_cast<float>(used) * box.width);
            line.widths.push_back(0);
            ++graphemes;
        }
        line.end = out.text.size();
        line.bounds = {box.x, box.y, static_cast<float>(used) * box.width, box.height};
        out.lines.push_back(std::move(line));
    }
    out.anchor = out.focus = last;
    return out;
}

Element text_grid(TextGridOptions options, std::shared_ptr<const cells::Source> source, std::source_location where) {
    Element grid = text_grid(std::move(options), where);
    grid.configure = [source = std::move(source)](void* made) { static_cast<TextGrid*>(made)->use(source); };
    return grid;
}

void register_text_grid() { register_type(component_type<TextGrid>()); }

}  // namespace omui
