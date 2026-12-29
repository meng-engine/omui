module omui.ui.text_grid;

import std;
import omui.core;
import mrender.cells;
import mlibs.unicode;

namespace omui::cells {

namespace {

constexpr Color none{0, 0, 0, 0};

// The cells a grapheme takes: one, or two for a wide one.
std::size_t columns_of(std::string_view grapheme) {
    std::array<char32_t, 16> points{};
    std::size_t              count = 0;
    for (std::size_t at = 0; at < grapheme.size() && count < points.size();) {
        const auto [point, length] = mlibs::unicode::decode(grapheme, at);
        points[count++] = point;
        at += std::max<std::size_t>(1, length);
    }
    return static_cast<std::size_t>(std::clamp(mlibs::unicode::columns({points.data(), count}), 1, 2));
}

// Text laid in cells from `column` on, a grapheme after another, until the width: the bytes that found room.
std::size_t lay(std::string_view text, std::span<Cell> cells, const Cell& look) {
    std::size_t column = 0, begin = 0;
    while (begin < text.size()) {
        const std::size_t end = mlibs::unicode::next_grapheme(text, begin);
        const std::string_view grapheme = text.substr(begin, end - begin);
        const auto wide = columns_of(grapheme);
        if (column + wide > cells.size()) break;
        cells[column] = look;
        cells[column].text = grapheme;
        if (wide == 2) {
            cells[column + 1] = look;
            cells[column + 1].text.clear();
        }
        column += wide;
        begin = end;
    }
    return begin;
}

bool is_blank(const Cell& cell) { return cell.text == " "; }

// What parts a word from the next: blanks, brackets, quotes and what lists are written with. A path, an address and a
// name with a dash or a dot in it are one word.
bool parts_words(std::string_view text) {
    static constexpr std::string_view marks = "()[]{}<>\"'`|,;";
    if (text.empty()) return false;  // the rest of a wide one
    if (text == " ") return true;
    if (text.size() == 1) return marks.contains(text.front());
    static constexpr std::array<std::string_view, 14> wide{"，", "。", "、", "；", "：", "（", "）", "「", "」", "《", "》", "“", "”", "│"};
    return std::ranges::contains(wide, text);
}

std::vector<Cell> cells_at(const Source& source, std::int64_t row) {
    std::vector<Cell> cells(static_cast<std::size_t>(std::max(0, source.columns())), blank());
    if (source.rows().holds(row)) source.read(row, cells);
    return cells;
}

void append(std::string& out, std::span<const Cell> cells, std::pair<int, int> columns, bool trim) {
    auto [begin, end] = whole(cells, columns);
    if (trim)
        while (end > begin && is_blank(cells[static_cast<std::size_t>(end - 1)])) --end;
    for (int column = begin; column < end; ++column) out += cells[static_cast<std::size_t>(column)].text;
}

}  // namespace

Cell blank() {
    Cell cell;
    cell.foreground = none;
    cell.background = none;
    return cell;
}

std::vector<Cell> cells_of(std::string_view text, const Cell& look) {
    std::vector<Cell> cells(text.size() * 2, blank());  // more than it takes: no grapheme is of no byte
    std::size_t       used = 0;
    for (std::size_t begin = 0; begin < text.size();) {
        const std::size_t end = mlibs::unicode::next_grapheme(text, begin);
        (void)lay(text.substr(begin, end - begin), std::span(cells).subspan(used), look);
        used += columns_of(text.substr(begin, end - begin));
        begin = end;
    }
    cells.resize(used);
    return cells;
}

Lines::Lines(int columns, std::size_t kept) : columns_(std::max(1, columns)), kept_(std::max<std::size_t>(1, kept)) {}

const Lines::Row* Lines::at(std::int64_t row) const {
    return rows().holds(row) ? &rows_[static_cast<std::size_t>(row - first_)] : nullptr;
}

Lines::Row* Lines::made(std::int64_t row) {
    if (row < first_ || row > rows().end) return nullptr;
    if (row == rows().end) {
        if (rows_.size() == kept_) {
            // The oldest let go is the one made next: its cells' room serves again.
            rows_.push_back(std::move(rows_.front()));
            rows_.pop_front();
            ++first_;
        } else {
            rows_.emplace_back();
        }
    }
    Row& made = rows_[static_cast<std::size_t>(row - first_)];
    made.cells.assign(static_cast<std::size_t>(columns_), blank());
    made.revision = ++changes_;
    made.continues = false;
    return &made;
}

void Lines::put(std::int64_t row, std::string_view text, const Cell& look) {
    if (Row* made = this->made(row)) (void)lay(text, made->cells, look);
}

void Lines::put(std::int64_t row, std::span<const Cell> cells, bool continues) {
    Row* made = this->made(row);
    if (!made) return;
    std::ranges::copy(cells.first(std::min(cells.size(), made->cells.size())), made->cells.begin());
    made->continues = continues;
}

std::int64_t Lines::add(std::string_view text, const Cell& look) {
    const std::int64_t first = rows().end;
    for (std::size_t begin = 0; begin <= text.size();) {
        const std::size_t end = std::min(text.find('\n', begin), text.size());
        std::string_view line = text.substr(begin, end - begin);
        do {
            Row* made = this->made(rows().end);
            const std::size_t laid = lay(line, made->cells, look);
            if (laid == 0) break;  // no room for even one: a wide one in a grid a column wide
            line.remove_prefix(laid);
            made->continues = !line.empty();
        } while (!line.empty());
        begin = end + 1;
    }
    return first;
}

void Lines::clear() {
    first_ = rows().end;
    rows_.clear();
    cursor_.reset();
}

std::uint64_t Lines::revision(std::int64_t row) const {
    const Row* held = at(row);
    return held ? held->revision : 0;
}

void Lines::read(std::int64_t row, std::span<Cell> cells) const {
    if (const Row* held = at(row)) std::ranges::copy(held->cells | std::views::take(cells.size()), cells.begin());
}

bool Lines::continues(std::int64_t row) const {
    const Row* held = at(row);
    return held && held->continues;
}

std::pair<int, int> Selection::columns_of(std::int64_t row, int columns) const noexcept {
    const Place first = begin(), last = end();
    if (empty() || row < first.row || row > last.row) return {0, 0};
    if (block) {
        const auto [left, right] = std::minmax(from.column, to.column);
        return {std::clamp(left, 0, columns), std::clamp(right, 0, columns)};
    }
    return {row == first.row ? std::clamp(first.column, 0, columns) : 0, row == last.row ? std::clamp(last.column, 0, columns) : columns};
}

std::pair<int, int> whole(std::span<const Cell> cells, std::pair<int, int> columns) noexcept {
    const auto count = static_cast<int>(cells.size());
    int        begin = std::clamp(columns.first, 0, count), end = std::clamp(columns.second, begin, count);
    if (begin == end) return {begin, end};
    while (begin > 0 && cells[static_cast<std::size_t>(begin)].text.empty()) --begin;
    while (end < count && cells[static_cast<std::size_t>(end)].text.empty()) ++end;
    return {begin, end};
}

std::string text_of(const Source& source, std::int64_t row) {
    std::string out;
    append(out, cells_at(source, row), {0, source.columns()}, true);
    return out;
}

std::string text_of(const Source& source, const Selection& chosen) {
    std::string out;
    if (chosen.empty()) return out;
    const Rows         held = source.rows();
    const std::int64_t last = std::min(chosen.end().row, held.end - 1);
    for (std::int64_t row = std::max(chosen.begin().row, held.first); row <= last; ++row) {
        const auto columns = chosen.columns_of(row, source.columns());
        const bool goes_on = !chosen.block && row < last && source.continues(row);
        append(out, cells_at(source, row), columns, !goes_on && (chosen.block || columns.second == source.columns()));
        // A line's end is in it where the rows after it are too.
        if (row < last && !goes_on) out += '\n';
    }
    return out;
}

Selection word_at(const Source& source, Place place) {
    const int columns = source.columns();
    if (columns <= 0 || !source.rows().holds(place.row)) return {place, place};
    place.column = std::clamp(place.column, 0, columns - 1);
    std::vector<Cell> cells = cells_at(source, place.row);
    const auto [cell, after] = whole(cells, {place.column, place.column + 1});
    if (parts_words(cells[static_cast<std::size_t>(cell)].text)) return {{place.row, cell}, {place.row, after}};
    // Back and on, over the edge of a line cut at the width.
    Place first{place.row, cell}, last{place.row, after};
    for (std::vector<Cell> row = cells;;) {
        while (first.column > 0 && !parts_words(row[static_cast<std::size_t>(first.column - 1)].text)) --first.column;
        if (first.column > 0 || !source.rows().holds(first.row - 1) || !source.continues(first.row - 1)) break;
        row = cells_at(source, first.row - 1);
        if (parts_words(row.back().text)) break;
        first = {first.row - 1, columns};
    }
    for (std::vector<Cell> row = std::move(cells);;) {
        while (last.column < columns && !parts_words(row[static_cast<std::size_t>(last.column)].text)) ++last.column;
        if (last.column < columns || !source.continues(last.row) || !source.rows().holds(last.row + 1)) break;
        row = cells_at(source, last.row + 1);
        if (parts_words(row.front().text)) break;
        last = {last.row + 1, 0};
    }
    return {first, last};
}

Selection line_at(const Source& source, std::int64_t row) {
    std::int64_t first = row, last = row;
    while (source.rows().holds(first - 1) && source.continues(first - 1)) --first;
    while (source.rows().holds(last + 1) && source.continues(last)) ++last;
    return {{first, 0}, {last, source.columns()}};
}

}  // namespace omui::cells
