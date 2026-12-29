// The rows a grid shows, without a grid: text laid in cells, rows that keep their numbers, what is chosen and what it is
// as text.
import std;
import omui.ui.text_grid;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui::cells;

namespace {

std::string shown(const Source& source, std::int64_t row) { return text_of(source, row); }

}  // namespace

static UTest cases{"ui.text_grid.source", [] {

    "text in cells: a wide grapheme takes two, one made of many code points is one, the rest is cut"_test = [] {
        const std::vector<Cell> cells = cells_of("a中e\u0301!");
        expect(eq(cells.size(), std::size_t{5}));
        expect(cells[1].text == "中" && cells[2].text.empty() && cells[3].text == "e\u0301" && cells[4].text == "!");
        Lines lines(4);
        lines.put(0, "ab中文");  // the second would begin in the fourth column and end past it
        expect(eq(shown(lines, 0), std::string("ab中")));
        expect(lines.rows().first == 0 && lines.rows().end == 1);
    };

    "added text wraps at the width, and the rows of one line are one line again when copied"_test = [] {
        Lines lines(10);
        expect(eq(lines.add("a line of text longer than ten\nand another"), std::int64_t{0}));
        expect(eq(lines.rows().end, std::int64_t{5}));
        expect(lines.continues(0) && lines.continues(1) && !lines.continues(2) && lines.continues(3) && !lines.continues(4));
        expect(eq(text_of(lines, Selection{{0, 2}, {4, 1}}), std::string("line of text longer than ten\nand another")));
        expect(eq(text_of(lines, Selection{{4, 1}, {0, 2}}), std::string("line of text longer than ten\nand another"))) << "the other way about";
        expect(eq(text_of(lines, Selection{{0, 2}, {2, 6}, true}), std::string("line\nxt l\nthan"))) << "a rectangle: its rows apart";
    };

    "the oldest rows go beyond what is kept, and every other keeps its number"_test = [] {
        Lines lines(8, 3);
        for (int row = 0; row < 5; ++row) lines.add(std::format("row {}", row));
        expect(lines.rows().first == 2 && lines.rows().end == 5);
        expect(shown(lines, 2) == "row 2" && shown(lines, 4) == "row 4" && shown(lines, 1).empty());
        const std::uint64_t before = lines.revision(3);
        lines.put(4, "changed");
        expect(lines.revision(3) == before && shown(lines, 4) == "changed");
        lines.put(9, "not next");
        expect(eq(lines.rows().end, std::int64_t{5})) << "a row after a gap is none";
    };

    "a wide grapheme cut by an edge is chosen whole"_test = [] {
        Lines lines(8);
        lines.put(0, "a中b");
        expect(eq(text_of(lines, Selection{{0, 2}, {0, 3}}), std::string("中")));
        expect(eq(text_of(lines, Selection{{0, 0}, {0, 2}}), std::string("a中")));
    };

    "a word is what holds together: a path, an address; over a line cut at the width"_test = [] {
        Lines lines(20);
        lines.put(0, "see ./src/main.cpp:12 (now)");
        const Selection path = word_at(lines, {0, 8});
        expect(eq(text_of(lines, path), std::string("./src/main.cpp:1"))) << "as far as the row goes: nothing follows it";
        lines.clear();
        const std::int64_t first = lines.add("go to https://openlifa.org/spec now");
        expect(eq(text_of(lines, word_at(lines, {first, 10})), std::string("https://openlifa.org/spec")));
        expect(eq(text_of(lines, word_at(lines, {first + 1, 1})), std::string("https://openlifa.org/spec"))) << "from its second row";
        expect(eq(text_of(lines, line_at(lines, first + 1)), std::string("go to https://openlifa.org/spec now")));
        expect(eq(text_of(lines, word_at(lines, {first, 2})), std::string(" "))) << "a blank alone";
    };

}};
