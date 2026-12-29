// The text grid as a person, a program and an agent meet it: rows drawn once and again only where they changed; read
// at the end and further up; text chosen by cells and copied; what is typed, an input method's writing and the pointer
// given to its program; read, searched and scrolled by an agent; the same cells in a terminal.
import std;
import mlibs.text.harfbuzz;

import omui.accessibility;
import omui.host.headless;
import omui.host.terminal;
import omui.ui.base;
import omui.ui.text_grid;
import mrender.text;
import mrender.vector;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace a11y = omui::accessibility;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection all = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return all;
}

HeadlessOptions options(Size size, float scale) {
    HeadlessOptions made;
    made.size = size;
    made.scale = scale;
    made.fonts = &fonts();
    return made;
}

// A grid over rows in memory, and what it told its program.
struct Screen {
    std::shared_ptr<cells::Lines> lines;
    Signal<std::int64_t>          revision = signal(std::int64_t{0});
    std::vector<std::string>      told;
    std::pair<int, int>           room;
    Headless                      h;
    const mrender::DisplayList*   shown = nullptr;  // the last frame's

    explicit Screen(int columns = 40, std::size_t kept = 1'000, TextGridOptions with = {}, Size size = {400, 200}, float scale = 1)
        : lines(std::make_shared<cells::Lines>(columns, kept)), h(options(size, scale)) {
        with.id = "grid";
        with.revision = revision;
        with.label = "Output";
        with.grow = 1.0f;
        with.on_resized = [this](int columns, int rows) { room = {columns, rows}; };
        with.on_key = [this](std::string key, std::string kind, std::vector<std::string> mods, bool, bool writes) {
            told.push_back(std::format("{} {}{}{}", kind, mods.empty() ? "" : mods.front() + "+", key, writes ? " writes" : ""));
        };
        with.on_activated = [this](int column, std::int64_t row) { told.push_back(std::format("activated {},{}", row, column)); };
        with.on_typed = [this](std::string text) { told.push_back("typed " + text); };
        with.on_pasted = [this](std::string text) { told.push_back("pasted " + text); };
        with.on_pointed = [this](std::string button, int column, std::string kind, std::vector<std::string>, int row, double turns) {
            told.push_back(std::format("{} {} {},{} {:.1f}", kind, button, row, column, turns));
        };
        h.mount("main", column({.grow = 1}, {std::move(text_grid(std::move(with), lines).prop("undo_scope", Source(Value(true))))}));
        h.step();
        h.step();
    }
    TextGrid& grid() { return *h.runtime().component<TextGrid>(node()); }
    NodeId node() { return h.find("grid"); }
    void changed() {
        revision.set(revision.peek() + 1);
        shown = h.step().list;
    }
    void add(int rows) {
        for (int each = 0; each < rows; ++each) lines->add(std::format("line {}", lines->rows().end));
        changed();
    }
    Point middle(cells::Place place) {
        const Rect box = grid().box_of(place);
        return {box.x + box.width / 2, box.y + box.height / 2};
    }
    Point edge(cells::Place place) {
        const Rect box = grid().box_of(place);
        return {box.x + 1, box.y + box.height / 2};
    }
    void press(Point at, int clicks = 1, Modifiers mods = {}) { h.step({pointer(at, PointerKind::down, clicks, mods)}); }
    void release(Point at) { h.step({pointer(at, PointerKind::up)}); }
    static PointerEvent finger(Point at, PointerKind kind) {
        PointerEvent e = pointer(at, kind);
        e.type = PointerType::touch;
        return e;
    }
    static PointerEvent pointer(Point at, PointerKind kind, int clicks = 1, Modifiers mods = {}) {
        PointerEvent e;
        e.kind = kind, e.position = at, e.mods = mods, e.clicks = static_cast<std::uint8_t>(clicks);
        e.button = kind == PointerKind::move ? MouseButton::none : MouseButton::left, e.buttons = kind == PointerKind::up ? 0u : 1u;
        return e;
    }
    std::string chosen() { return cells::text_of(*lines, grid().chosen()); }
    std::string clipboard() {
        std::string text;
        h.runtime().read_clipboard([&](std::string held) { text = std::move(held); });
        return text;
    }
    spec::Envelope act(std::string_view action, Value args = {}) {
        Invocation call;
        call.actor = {"agent", "test", {}};
        call.args = std::move(args);
        return h.tree().act("main/grid", action, call);
    }
    Value value() {
        for (const auto& each : h.tree().snapshot({}).nodes)
            if (each.id == "main/grid") return each.value;
        return {};
    }
};

// The text and the screen by turns, each its own stretch of numbers.
struct Two final : cells::Source {
    cells::Lines text{40}, screen{40};
    bool         own = false;
    static constexpr std::int64_t apart = std::int64_t{1} << 40;
    [[nodiscard]] const cells::Lines& now() const { return own ? screen : text; }
    [[nodiscard]] std::int64_t from() const { return own ? apart : 0; }
    [[nodiscard]] int columns() const override { return 40; }
    [[nodiscard]] cells::Rows rows() const override { return {now().rows().first + from(), now().rows().end + from()}; }
    [[nodiscard]] std::uint64_t revision(std::int64_t row) const override { return now().revision(row - from()); }
    void read(std::int64_t row, std::span<cells::Cell> into) const override { now().read(row - from(), into); }
};

// The rows of pixels a new frame of the runtime's changes.
struct Damage {
    mrender::DamageTracker    tracker;
    mrender::text::GlyphCache glyphs{fonts()};
    std::size_t operator()(Screen& screen) {
        std::size_t rows = 0;
        const auto& px = screen.h.pixels();
        for (const auto& each : tracker.update(*screen.shown, px.width(), px.height(), screen.h.options().scale, {.glyphs = &glyphs})) rows += static_cast<std::size_t>(each.bottom - each.top);
        return rows;
    }
};

}  // namespace

static UTest cases{"ui.text_grid", [] {

    "its size in whole cells told at first and when it changes, each cell whole pixels of the display"_test = [] {
        for (const float scale : {1.0f, 1.25f, 1.5f, 2.0f}) {
            Screen     screen(40, 1'000, {}, {400, 200}, scale);
            const Size cell = screen.grid().cell_size();
            expect(std::abs(cell.width * scale - std::round(cell.width * scale)) < 1e-3f && std::abs(cell.height * scale - std::round(cell.height * scale)) < 1e-3f)
                << std::format("a cell of {} by {} at {}", cell.width, cell.height, scale);
            expect(screen.room == std::pair(static_cast<int>(400 / cell.width), static_cast<int>(200 / cell.height))) << std::format("{} by {}", screen.room.first, screen.room.second);
            screen.h.step({ResizeEvent{{800, 300}, scale}});
            expect(screen.room == std::pair(static_cast<int>(800 / cell.width), static_cast<int>(300 / cell.height)));
        }
    };

    "a row that changed is read and drawn again, and it alone"_test = [] {
        Screen screen;
        screen.add(8);
        Damage damage;
        (void)damage(screen);
        const std::uint64_t made = screen.grid().rows_made();
        expect(eq(damage(screen), std::size_t{0}));
        screen.lines->put(3, "another text");
        screen.changed();
        expect(eq(screen.grid().rows_made() - made, std::uint64_t{1}));
        const auto high = static_cast<std::size_t>(screen.grid().cell_size().height);
        const std::size_t rows = damage(screen);
        expect(rows >= high / 2 && rows <= high + 4) << std::format("a row {} pixels high changed: {} drawn again", high, rows);
        screen.add(1);
        expect(eq(screen.grid().rows_made() - made, std::uint64_t{2}));
        const std::size_t added = damage(screen);
        expect(added <= high + 4) << std::format("a row added below the others is its own alone: {} drawn again", added);
        screen.lines->set_cursor(cells::Cursor{.at = {5, 2}, .blinks = false});
        screen.changed();
        (void)damage(screen);
        screen.lines->set_cursor(cells::Cursor{.at = {5, 3}, .blinks = false});
        screen.changed();
        expect(eq(screen.grid().rows_made() - made, std::uint64_t{2})) << "a cursor that moves draws no row";
        expect(damage(screen) <= high + 4);
    };

    "read at its end it stays there; read further up it stays on its text, whatever is let go above"_test = [] {
        Screen screen(40, 30);
        screen.add(30);
        const int rows = screen.room.second;
        expect(eq(screen.grid().in_view().first, std::int64_t{30} - rows));
        screen.add(5);
        expect(eq(screen.grid().in_view().first, std::int64_t{35} - rows)) << "five came, five went";
        (void)screen.act("scroll_by", Value{}.set("rows", -8));
        screen.h.step();
        const std::int64_t top = screen.grid().in_view().first;
        expect(eq(top, std::int64_t{27} - rows));
        screen.add(2);
        expect(eq(screen.grid().in_view().first, top)) << "what is read stays in its place";
        screen.h.scroll(screen.middle({top + 1, 1}), {0, 10'000});
        screen.h.settle();
        screen.add(3);
        expect(eq(screen.grid().in_view().first, std::int64_t{40} - rows)) << "scrolled to the end by hand: it follows again";
    };

    "text chosen by a drag, a word, a line, a rectangle, and copied"_test = [] {
        Screen screen;
        screen.lines->add("cat ./src/main.cpp | head");
        screen.lines->add("int main() {}");
        screen.lines->add("中文 mixed");
        screen.changed();
        screen.press(screen.edge({0, 4}));
        screen.h.step({Screen::pointer(screen.edge({1, 3}), PointerKind::move)});
        expect(eq(screen.chosen(), std::string("./src/main.cpp | head\nint")));
        screen.release(screen.edge({1, 3}));
        screen.h.key(Key::c, Modifier::ctrl);
        expect(eq(screen.clipboard(), std::string("./src/main.cpp | head\nint")));
        screen.press(screen.edge({1, 8}), 1, Modifier::shift);
        screen.release(screen.edge({1, 8}));
        expect(eq(screen.chosen(), std::string("./src/main.cpp | head\nint main"))) << "Shift goes on from where it began";
        screen.press(screen.middle({0, 8}), 2);
        expect(eq(screen.chosen(), std::string("./src/main.cpp")));
        screen.h.step({Screen::pointer(screen.middle({0, 22}), PointerKind::move)});
        expect(eq(screen.chosen(), std::string("./src/main.cpp | head"))) << "by whole words";
        screen.release(screen.middle({0, 22}));
        screen.press(screen.middle({1, 2}), 3);
        screen.release(screen.middle({1, 2}));
        expect(eq(screen.chosen(), std::string("int main() {}")));
        screen.press(screen.edge({0, 0}), 1, Modifier::alt);
        screen.h.step({Screen::pointer(screen.edge({2, 3}), PointerKind::move, 1, Modifier::alt)});
        screen.release(screen.edge({2, 3}));
        expect(eq(screen.chosen(), std::string("cat\nint\n中文"))) << "a rectangle, the wide one it cuts whole";
        screen.h.key(Key::escape);
        expect(screen.grid().chosen().empty());
        // What was chosen goes with its text.
        screen.press(screen.middle({1, 1}), 2);
        screen.release(screen.middle({1, 1}));
        screen.lines->put(0, "elsewhere");
        screen.changed();
        expect(eq(screen.chosen(), std::string("int")));
        screen.lines->put(1, "changed");
        screen.changed();
        expect(screen.grid().chosen().empty());
    };

    "dragged past an edge it scrolls on, and goes on choosing"_test = [] {
        Screen screen;
        screen.add(100);
        (void)screen.act("scroll_to", Value{}.set("row", 0));
        screen.h.step();
        screen.press(screen.edge({1, 0}));
        const Point below{50, 260};
        screen.h.step({Screen::pointer(below, PointerKind::move)});
        screen.h.advance(seconds(1));
        expect(screen.grid().in_view().first > 5) << screen.grid().in_view().first;
        expect(screen.grid().chosen().end().row > 15);
        screen.release(below);
        const std::int64_t top = screen.grid().in_view().first;
        screen.h.advance(seconds(0.5));
        expect(eq(screen.grid().in_view().first, top)) << "let go, it stops";
    };

    "what is typed is its program's: keys, text, Tab too; the chords that copy, paste and scroll are the grid's"_test = [] {
        Screen screen(40, 1'000, {.takes_input = true});
        screen.lines->add("$ ");
        screen.lines->set_cursor(cells::Cursor{.at = {0, 2}});
        screen.changed();
        screen.press(screen.middle({0, 5}));
        screen.release(screen.middle({0, 5}));
        screen.told.clear();
        const auto down = [](Key key, Modifiers mods = {}) { return KeyEvent{.kind = KeyKind::down, .key = key, .mods = mods}; };
        screen.h.step({down(Key::a), TextEvent{"a"}, KeyEvent{.kind = KeyKind::up, .key = Key::a}});
        screen.h.key(Key::tab);
        screen.h.key(Key::c, Modifier::ctrl);
        screen.h.key(Key::up);
        expect(eq(screen.told, std::vector<std::string>{"down A writes", "typed a", "up A", "down Tab", "up Tab", "down ctrl+C", "up ctrl+C", "down Up", "up Up"}));
        expect(screen.h.runtime().focused() == screen.node()) << "Tab is the program's: the focus stays";
        screen.told.clear();
        // Alt with a letter is the chord, whatever text the system gives with it; a text with two held (AltGr) is written.
        screen.h.step({down(Key::b, Modifier::alt), TextEvent{"b"}});
        screen.h.step({down(Key::q, Modifiers(Modifier::ctrl) | Modifier::alt), TextEvent{"@"}});
        expect(eq(screen.told, std::vector<std::string>{"down alt+B", "down ctrl+Q writes", "typed @"}));
        screen.told.clear();
        screen.press(screen.middle({0, 0}), 2);
        screen.release(screen.middle({0, 0}));
        screen.h.key(Key::c, Modifiers(Modifier::ctrl) | Modifier::shift);
        expect(eq(screen.clipboard(), std::string("$")));
        screen.h.runtime().set_clipboard_text("ls -l\n");
        screen.h.key(Key::v, Modifiers(Modifier::ctrl) | Modifier::shift);
        expect(eq(screen.told, std::vector<std::string>{"pasted ls -l\n"}));
        // An input method's writing stands at the cursor until it is text.
        screen.told.clear();
        screen.h.step({PreeditEvent{"ni", 2, 2}});
        const auto writing = screen.h.pixels().bytes();
        const std::vector<std::byte> before(std::as_bytes(writing).begin(), std::as_bytes(writing).end());
        expect(screen.told.empty());
        screen.h.step({PreeditEvent{"", -1, -1}, TextEvent{"你"}});
        expect(eq(screen.told, std::vector<std::string>{"typed 你"}));
        expect(!std::ranges::equal(std::as_bytes(screen.h.pixels().bytes()), before)) << "the writing was shown";
    };

    "the pointer given to its program by cells; with Shift it chooses as ever"_test = [] {
        Screen screen(40, 1'000, {.takes_input = true, .takes_pointer = TextGridTakesPointer::all});
        screen.add(100);
        const std::int64_t top = screen.grid().in_view().first;
        screen.told.clear();
        screen.press(screen.middle({top + 2, 5}));
        screen.h.step({Screen::pointer(screen.middle({top + 3, 6}), PointerKind::move)});
        screen.release(screen.middle({top + 3, 6}));
        expect(eq(screen.told, std::vector<std::string>{"down left 2,5 0.0", "move  3,6 0.0", "up left 3,6 0.0"}));
        screen.told.clear();
        screen.h.scroll(screen.middle({top + 1, 1}), {0, -2 * screen.grid().cell_size().height});
        expect(eq(screen.told, std::vector<std::string>{"wheel  1,1 -2.0"}));
        expect(eq(screen.grid().in_view().first, top));
        screen.press(screen.edge({top, 0}), 1, Modifier::shift);
        screen.h.step({Screen::pointer(screen.edge({top, 4}), PointerKind::move, 1, Modifier::shift)});
        expect(eq(screen.chosen(), std::string("line")));
    };

    "a cell asked for: tapped, or clicked with Ctrl; not one scrolled over, held long or pressed alone"_test = [] {
        Screen screen;
        screen.add(100);
        const std::int64_t top = screen.grid().in_view().first;
        const Point        at = screen.middle({top + 2, 3});
        const auto         tap = [&](Point from, Point to, double held) {
            screen.told.clear();
            screen.h.step({Screen::finger(from, PointerKind::down)});
            if (!(from == to)) screen.h.step({Screen::finger(to, PointerKind::move)});
            screen.h.advance(seconds(held));
            screen.h.step({Screen::finger(to, PointerKind::up)});
            screen.h.settle();
            return screen.told;
        };
        expect(eq(tap(at, at, 0.05), std::vector{std::format("activated {},3", top + 2)}));
        expect(tap(at, at, 0.8).empty()) << "held: its menu, not the cell";
        expect(tap(at, {at.x, at.y + 60}, 0.05).empty() && screen.grid().in_view().first < top) << "a finger that moves scrolls";
        (void)screen.act("scroll_to", Value{}.set("row", top));
        screen.h.step();
        screen.told.clear();
        screen.press(at);
        screen.release(at);
        expect(screen.told.empty());
        screen.press(at, 1, primary_modifier());
        screen.release(at);
        expect(eq(screen.told, std::vector{std::format("activated {},3", top + 2)}));
    };

    "a program's screen of its own: read at its end, nothing of the text before chosen, a finger's swipe its program's"_test = [] {
        auto     two = std::make_shared<Two>();
        Headless h(options({400, 200}, 1));
        auto     changes = signal(std::int64_t{0});
        auto     takes = signal(TextGridTakesPointer::none);
        std::vector<std::string> told;
        for (int row = 0; row < 100; ++row) two->text.add(std::format("line {}", row));
        for (int row = 0; row < 12; ++row) two->screen.add(std::format("~ {}", row));
        TextGridOptions with{.id = "grid", .revision = changes, .takes_pointer = takes, .grow = 1.0f};
        with.on_pointed = [&](std::string, int column, std::string kind, std::vector<std::string>, int row, double turns) { told.push_back(std::format("{} {},{} {:.0f}", kind, row, column, turns)); };
        with.on_activated = [&](int column, std::int64_t row) { told.push_back(std::format("activated {},{}", row - Two::apart, column)); };
        h.mount("main", column({.grow = 1}, {text_grid(std::move(with), two)}));
        h.step(), h.step();
        TextGrid&  grid = *h.runtime().component<TextGrid>(h.find("grid"));
        const auto turn = [&](bool own) {
            two->own = own, takes.set(own ? TextGridTakesPointer::wheel : TextGridTakesPointer::none), changes.set(changes.peek() + 1);
            h.step();
        };
        expect(eq(grid.in_view().first, std::int64_t{88}));
        grid.choose({{90, 0}, {91, 4}});
        h.scroll({50, 50}, {0, -400});
        h.settle();
        turn(true);
        expect(eq(grid.in_view().first, Two::apart) && grid.chosen().empty());
        const Rect  box = grid.box_of({Two::apart + 6, 4});
        const Point at{box.x + 4, box.y + 8};
        h.step({Screen::finger(at, PointerKind::down)});
        h.step({Screen::finger({at.x, at.y - 2 * box.height}, PointerKind::move)});
        h.step({Screen::finger({at.x, at.y - 2 * box.height}, PointerKind::up)});
        expect(eq(told, std::vector<std::string>{"wheel 6,4 2"}));
        told.clear();
        h.step({Screen::finger(at, PointerKind::down)});
        h.step({Screen::finger(at, PointerKind::up)});
        expect(eq(told, std::vector<std::string>{"activated 6,4"})) << "a tap is still the grid's";
        h.step({Screen::pointer(at, PointerKind::down, 2)});
        h.step({Screen::pointer(at, PointerKind::up)});
        expect(!grid.chosen().empty()) << "and a mouse chooses";
        turn(false);
        expect(eq(grid.in_view().first, std::int64_t{88}) && grid.chosen().empty());
    };

    "the two colours changed about are whoever's they are"_test = [] {
        Screen screen(20, 100, {}, {200, 60});
        cells::Cell own = cells::blank(), red = cells::blank();
        own.style = cells::style::inverse;
        red.foreground = Color::hex(0xff0000), red.style = cells::style::inverse;
        std::vector<cells::Cell> row(20, cells::blank());
        std::ranges::fill(std::span(row).first(4), own), std::ranges::fill(std::span(row).subspan(4, 4), red);
        screen.lines->put(0, row);
        screen.changed();
        const auto& px = screen.h.pixels();
        const auto  at = [&](int column) { const Point here = screen.middle({0, column}); return px.row(static_cast<int>(here.y))[static_cast<int>(here.x)]; };
        const Color text = screen.h.runtime().theme().color("text");
        expect(std::abs(at(1).r / 255.0f - text.r) < 0.01f && std::abs(at(1).b / 255.0f - text.b) < 0.01f) << "the theme's text as the ground";
        expect(at(5).r == 255 && at(5).g == 0);
        expect(at(9).r == 255 && at(9).g == 255);
    };

    "a row of keys beside it writes to it and takes no focus from it"_test = [] {
        auto     lines = std::make_shared<cells::Lines>(40);
        Headless h(options({400, 200}, 1));
        int      pressed = 0;
        h.mount("main", column({.grow = 1}, {text_grid({.id = "grid", .takes_input = true, .grow = 1}, lines), row({.id = "keys"}, {std::move(button({.id = "esc", .text = "Esc", .on_activated = [&] { ++pressed; }}).prop("focusable", Source(Value(false))))})}));
        h.step();
        h.runtime().focus(h.find("grid"));
        h.step();
        const Rect key = h.bounds("esc");
        h.click({key.x + key.width / 2, key.y + key.height / 2});
        expect(eq(pressed, 1));
        expect(h.runtime().focused() == h.find("grid"));
    };

    "an agent reads rows by their numbers, finds a text, scrolls and chooses, each choice taken back"_test = [] {
        Screen screen;
        screen.add(100);
        screen.lines->put(42, "an Error: here");
        screen.changed();
        const auto data = [](const spec::Envelope& answer) {
            const Value* said = answer.data_value();
            return said ? *said : Value{};
        };
        const Value rows = data(screen.act("read", Value{}.set("from", 41).set("to", 43)));
        expect(rows.get("text")->as_string() == "line 41\nan Error: here\n" && rows.get("end")->as_int() == 100);
        const Value found = data(screen.act("find", Value{}.set("text", "error").set("from", Value{})));
        expect(found.get("row")->as_int() == 42 && found.get("column")->as_int() == 3);
        (void)screen.act("scroll_to", Value{}.set("row", 42));
        screen.h.step();
        const Value seen = screen.value();
        expect(eq(seen.get("top")->as_int(), std::int64_t{42}));
        const Value::List from{Value(42), Value(3)}, to{Value(42), Value(8)};
        (void)screen.act("select", Value{}.set("from", Value(from)).set("to", Value(to)).set("block", Value{}));
        expect(eq(screen.chosen(), std::string("Error")));
        (void)screen.act("undo");
        expect(screen.grid().chosen().empty());
    };

    "a screen reader reads the rows in view as lines of text, and where the cursor is"_test = [] {
        Screen screen(40, 1'000, {.takes_input = true});
        screen.lines->add("$ ls\n中文 a.txt\n$ ");
        screen.lines->set_cursor(cells::Cursor{.at = {2, 2}});
        screen.changed();
        const auto layout = screen.h.runtime().text_layout(screen.node());
        expect(fatal(layout.has_value()));
        expect(eq(layout->text, std::string("$ ls\n中文 a.txt\n$ ")));
        expect(eq(layout->lines.size(), std::size_t{3}));
        expect(eq(layout->focus, std::size_t{5 + 9 + 2}));
        const Size cell = screen.grid().cell_size();
        expect(layout->lines[1].widths[0] == 2 * cell.width && layout->lines[1].positions[2] == 4 * cell.width);
    };

    "lines and blocks meet across cells, to the pixel, whatever the row's height"_test = [] {
        for (const float scale : {1.0f, 1.5f, 2.0f}) {
            Screen screen(12, 100, {.line_height = 1.6}, {200, 200}, scale);
            screen.lines->add("┌──┬──┐\n│  │  │\n├──┼──┤\n│  │  │\n└──┴──┘\n╔══╦══╗\n║  ║  ║\n╚══╩══╝\n████████");
            screen.changed();
            const auto& px = screen.h.pixels();
            const auto  dark = [&](int x, int y) { const auto each = px.row(y)[x]; return each.r < 200; };
            const Rect  corner = screen.grid().box_of({0, 0}), last = screen.grid().box_of({4, 6});
            const auto  middle = [&](const Rect& box) { return std::pair{static_cast<int>((box.x + box.width / 2) * scale - 0.5f), static_cast<int>((box.y + box.height / 2) * scale - 0.5f)}; };
            const auto [left, top] = middle(corner);
            const auto [right, bottom] = middle(last);
            int gaps = 0;
            for (int x = left; x <= right; ++x) gaps += !dark(x, top) + !dark(x, bottom);
            for (int y = top; y <= bottom; ++y) gaps += !dark(left, y) + !dark(right, y);
            expect(eq(gaps, 0)) << std::format("at {}: the frame has gaps", scale);
            const Rect bar = screen.grid().box_of({8, 0});
            const int  y = static_cast<int>((bar.y + 1) * scale);
            for (int x = static_cast<int>(bar.x * scale); x < static_cast<int>((bar.x + 8 * bar.width) * scale); ++x) gaps += !dark(x, y);
            expect(eq(gaps, 0)) << std::format("at {}: the bar has seams", scale);
        }
    };

    "in a terminal the cells are the ones it was given"_test = [] {
        auto lines = std::make_shared<cells::Lines>(24);
        cells::Cell red = cells::blank();
        red.foreground = Color::hex(0xff0000), red.style = cells::style::bold;
        lines->add("┌─ 中文 ─┐ plain");
        lines->add("red", red);
        Terminal terminal(TerminalOptions{.columns = 24, .rows = 4, .agent = false});
        terminal.mount("main", text_grid({.id = "grid", .grow = 1}, lines));
        terminal.settle();
        const std::string text = terminal.frame().text();
        expect(eq(text, std::string("┌─ 中文 ─┐ plain\nred\n"))) << text;
        const mrender::cells::Cell& shown = terminal.frame().at(0, 1);
        expect(shown.foreground == red.foreground);
    };

}};
