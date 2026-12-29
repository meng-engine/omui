// omui.ui.text_grid:source — what a text grid shows: rows of cells, held by whoever makes them.
//
// A cell is mrender.cells' (a grapheme, its colours, its style): what a terminal's picture is read back into is what is
// shown here, so a grid shown in a terminal gives the same cells. Rows are numbered from 0 in the order they were made
// and keep their numbers when the oldest are let go: what is chosen, and where a person reads, stays on its text.
export module omui.ui.text_grid:source;

import std;
import omui.core;
import mrender.cells;

export namespace omui::cells {

using mrender::cells::Cell;
namespace style {
using mrender::cells::style::bold, mrender::cells::style::italic, mrender::cells::style::underline, mrender::cells::style::strikethrough,
    mrender::cells::style::inverse;
}

// A cell with nothing in it. A colour of no opacity is the grid's own: the theme's text, and no ground. `style::inverse`
// changes the two about, whosever they are.
[[nodiscard]] Cell blank();
// A text as cells of one look, a wide grapheme in two.
[[nodiscard]] std::vector<Cell> cells_of(std::string_view text, const Cell& look = blank());

// A row by its number, and a column from 0. As an end of what is chosen: the edge before that column.
struct Place {
    std::int64_t row = 0;
    int          column = 0;
    [[nodiscard]] bool operator==(const Place& other) const noexcept { return row == other.row && column == other.column; }
    [[nodiscard]] bool operator<(const Place& other) const noexcept { return row != other.row ? row < other.row : column < other.column; }
};

// The rows there are: the first still held, and the one after the last.
struct Rows {
    std::int64_t first = 0, end = 0;
    [[nodiscard]] std::int64_t count() const noexcept { return end - first; }
    [[nodiscard]] bool holds(std::int64_t row) const noexcept { return row >= first && row < end; }
};

enum class CursorShape : std::uint8_t { block, bar, underline };
struct Cursor {
    Place                at;
    CursorShape          shape = CursorShape::block;
    bool                 blinks = true;
    std::optional<Color> color;  // none: the theme's accent
};

// Where the rows are. A program with rows of its own (a terminal's screen and what scrolled off it, a file in
// hexadecimal) says them by this; `Lines` below holds them itself. Asked on the interface's thread, and only for rows in
// view: `revision` once a row a frame, `read` only where the revision is another one.
class Source {
public:
    virtual ~Source() = default;
    [[nodiscard]] virtual int columns() const = 0;
    // Another stretch of numbers altogether (none of the rows there were) is another text: a program's screen of its own,
    // a text wrapped again at another width. It is read at its end, and nothing of it is chosen.
    [[nodiscard]] virtual Rows rows() const = 0;
    // Another number whenever what the row shows changed.
    [[nodiscard]] virtual std::uint64_t revision(std::int64_t row) const = 0;
    // The row's cells, `columns()` of them, blank before they are written. A wide grapheme is in its first cell, the
    // text of the one after it empty.
    virtual void read(std::int64_t row, std::span<Cell> cells) const = 0;
    // The row goes on in the next one: a line cut at the width, copied as one line.
    [[nodiscard]] virtual bool continues(std::int64_t) const { return false; }
    [[nodiscard]] virtual std::optional<Cursor> cursor() const { return std::nullopt; }
};

// Rows held in memory: put, added, the oldest let go beyond a number of them.
class Lines final : public Source {
public:
    explicit Lines(int columns, std::size_t kept = 10'000);

    // A row's text in one look (its colours and its style), cut at the width; the row after the last adds one.
    void put(std::int64_t row, std::string_view text, const Cell& look = blank());
    void put(std::int64_t row, std::span<const Cell> cells, bool continues = false);
    // Text after the last row, wrapped at the width; a line break begins another row. The number of its first row.
    std::int64_t add(std::string_view text, const Cell& look = blank());
    void set_cursor(std::optional<Cursor> cursor) { cursor_ = cursor; }
    void clear();

    [[nodiscard]] int columns() const override { return columns_; }
    [[nodiscard]] Rows rows() const override { return {first_, first_ + static_cast<std::int64_t>(rows_.size())}; }
    [[nodiscard]] std::uint64_t revision(std::int64_t row) const override;
    void read(std::int64_t row, std::span<Cell> cells) const override;
    [[nodiscard]] bool continues(std::int64_t row) const override;
    [[nodiscard]] std::optional<Cursor> cursor() const override { return cursor_; }

private:
    struct Row {
        std::vector<Cell> cells;
        std::uint64_t     revision = 0;
        bool              continues = false;
    };
    [[nodiscard]] const Row* at(std::int64_t row) const;
    Row* made(std::int64_t row);

    int                   columns_ = 80;
    std::size_t           kept_;
    std::deque<Row>       rows_;
    std::int64_t          first_ = 0;
    std::uint64_t         changes_ = 0;
    std::optional<Cursor> cursor_;
};

// What is chosen: the cells between two edges, in the order they are read, or (`block`) the rectangle between them.
struct Selection {
    Place from, to;  // `from` where it began, `to` where it went
    bool  block = false;
    [[nodiscard]] bool operator==(const Selection& other) const noexcept { return from == other.from && to == other.to && block == other.block; }
    [[nodiscard]] bool empty() const noexcept { return block ? from.column == to.column : from == to; }
    [[nodiscard]] Place begin() const noexcept { return from < to ? from : to; }
    [[nodiscard]] Place end() const noexcept { return from < to ? to : from; }
    // The columns of a row that are in it, [first, second); equal where none is.
    [[nodiscard]] std::pair<int, int> columns_of(std::int64_t row, int columns) const noexcept;
};

// The same columns with every wide grapheme they cut whole.
[[nodiscard]] std::pair<int, int> whole(std::span<const Cell> cells, std::pair<int, int> columns) noexcept;
// A row's text, without the blanks that end it.
[[nodiscard]] std::string text_of(const Source& source, std::int64_t row);
// What is chosen as text: a row a line, a line cut at the width one line, blanks that end a row left out.
[[nodiscard]] std::string text_of(const Source& source, const Selection& chosen);
// The word at a place: what holds together as one thing (a path, an address, a name), or the cell alone; and the line
// it is in, with the rows it goes on in.
[[nodiscard]] Selection word_at(const Source& source, Place place);
[[nodiscard]] Selection line_at(const Source& source, std::int64_t row);

}  // namespace omui::cells
