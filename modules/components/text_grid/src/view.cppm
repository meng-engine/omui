// omui.ui.text_grid:view — the grid's behaviour and its drawing.
export module omui.ui.text_grid:view;

import std;
import omui.core;
import omui.view;
import omui.ui.base;
import mlibs.text;
import mrender.vector;
import mrender.cells;
import :source;
import :text_grid_contract;

export namespace omui {

class TextGrid : public TextGridContract<TextGrid> {
public:
    static constexpr bool focusable = true;
    static constexpr bool clips = true;

    // The rows it shows (none: nothing). `text_grid(options, source)` gives them.
    void use(std::shared_ptr<const cells::Source> source);
    [[nodiscard]] const cells::Source* source() const noexcept { return source_.get(); }

    void mounted();
    void prop_changed(TextGridProp p);
    void restyle() { stale_ = true; }
    void laid_out();
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    [[nodiscard]] std::vector<Element> compose();
    void paint_over(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    // The rows in view as text laid out, with the cursor, for assistive technology.
    [[nodiscard]] std::optional<TextLayout> text_layout() const;

    ActResult read(ActContext& ctx, const ReadArgs& args);
    ActResult find(ActContext& ctx, const FindArgs& args);
    ActResult scroll_to(ActContext& ctx, const Value& row);
    ActResult scroll_by(ActContext& ctx, const Value& rows);
    ActResult select(ActContext& ctx, const SelectArgs& args);
    ActResult select_all(ActContext& ctx);
    ActResult select_none(ActContext& ctx);
    ActResult copy(ActContext& ctx);
    ActResult paste(ActContext& ctx);
    // Copying where nothing is chosen, letting go of it, and pasting where nothing is typed are for what is around it.
    [[nodiscard]] bool takes_key(std::string_view action) const;

    [[nodiscard]] const cells::Selection& chosen() const noexcept { return chosen_; }
    void choose(const cells::Selection& chosen);
    // A cell's size, in pixels of the interface: whole ones of the display.
    [[nodiscard]] Size cell_size() const;
    // The rows in view: the first, wholly or in part, and how many there is whole room for.
    [[nodiscard]] std::pair<std::int64_t, int> in_view() const;
    // The cell under a point of the window, and a cell's box there.
    [[nodiscard]] cells::Place cell_at(Point window) const;
    [[nodiscard]] Rect box_of(cells::Place place) const;
    // How many rows' cells have been read and drawn into lists of their own: a row that did not change is not.
    [[nodiscard]] std::uint64_t rows_made() const noexcept { return made_; }

    // What the node of its rows calls.
    void paint_rows(PaintContext& ctx) const;
    Size measure_rows(std::optional<float> width, mlibs::layout::Available available) const;
    bool on_pointer(EventContext& ctx, const PointerEvent& e);
    bool on_wheel(EventContext& ctx, const WheelEvent& e);
    void place(NodeId rows) noexcept { rows_ = rows; }

private:
    // The font's measure at the size and scale it is drawn at.
    struct Measure {
        float width = 8, height = 16, baseline = 12, size = 13;  // of a cell, and of the font
        float underline = 2, strike = 4;                         // below the baseline, and above it
        int   line = 1;                                          // a thin line's thickness, device pixels
        float scale = 1;
        std::uint64_t fonts = 0;
        const Theme*  theme = nullptr;  // whose, to tell it from another: never read
        std::vector<std::string> families;
        bool  characters = false;  // a terminal shows it: every character is its own, none is drawn
    };
    // A grapheme as glyphs, in its cell from the left and the baseline.
    struct Piece {
        mrender::FontRef     font;
        float                size = 0;
        std::uint32_t        glyph = 0;
        Point                at;
        std::optional<Color> color;
    };
    using Shaped = std::vector<Piece>;
    struct Run {  // glyphs of one font, size and colour in a row
        mrender::FontRef            font;
        float                       size = 0;
        Color                       color;
        std::vector<mrender::Glyph> glyphs;
    };
    // A row as it was last drawn, kept while it is the same.
    struct Drawn {
        std::int64_t         row = -1;
        std::uint64_t        revision = 0, times = 0, number = 0;
        std::pair<int, int>  chosen;
        std::uint64_t        seen = 0;
        mrender::DisplayList list;
    };
    struct Look {
        Color ink, ground;
    };
    struct TextHash {
        using is_transparent = void;
        std::size_t operator()(std::string_view text) const noexcept { return std::hash<std::string_view>{}(text); }
    };

    void look(Services& services) const;  // measures again where the style, the fonts or the scale changed
    [[nodiscard]] const Shaped& shaped(std::string_view text, std::uint8_t style, int columns) const;
    [[nodiscard]] Look look_of(const cells::Cell& cell) const;
    void draw_cells(mrender::DisplayList& list, std::span<const cells::Cell> row, std::pair<int, int> chosen, std::optional<Color> ink = std::nullopt) const;
    [[nodiscard]] Drawn& drawn(std::int64_t row) const;
    void paint_cursor(PaintContext& ctx, const cells::Cursor& cursor, float top) const;

    [[nodiscard]] NodeId view() const;                       // the scroll view
    [[nodiscard]] float rows_height() const;
    [[nodiscard]] Rect rows_box() const;                     // where the rows' node is, all of it
    // At a point of the rows' node: the cell, and the nearest edge between cells.
    [[nodiscard]] cells::Place cell(Point at) const;
    [[nodiscard]] cells::Place edge(Point at) const;
    void changed();
    void scroll(float to);                                   // the view's offset, at once
    void moved(double y);                                    // … as the view says it
    void show(std::int64_t row);                             // the least that brings it into view
    void drag_to(Point at);                                  // what is chosen goes to there; past the view's edge, it scrolls
    [[nodiscard]] bool grids(const KeyEvent& key) const;     // a chord the grid keeps while its program takes keys
    [[nodiscard]] bool typed_here() const;                   // it has the focus, and its window the system's
    bool on_finger(EventContext& ctx, const PointerEvent& e);  // where a swipe is its program's
    void ask(cells::Place at);                               // `activated`
    void tell(std::string_view kind, std::string_view button, Point at, Modifiers mods, double turns = 0);
    ActResult choosing(const cells::Selection& chosen, Value answer = {});  // chosen by an action: what was is how it is taken back
    void blink();                                            // the cursor whole, and blinking where it does
    [[nodiscard]] std::uint64_t held_by(const cells::Selection& chosen) const;  // of the rows it is in: another where one changed

    std::shared_ptr<const cells::Source> source_;
    NodeId              rows_;
    cells::Rows         held_;                 // the source's rows as last seen
    std::pair<int, int> room_{0, 0};           // columns and rows, as last told
    std::optional<cells::Cursor> cursor_;
    cells::Selection    chosen_;
    std::uint64_t       chosen_rows_ = 0;      // as held_by() had them when they were chosen
    bool                at_end_ = true, focused_ = false;
    float               offset_ = 0;           // the view's, where it is going
    float               rest_ = 0;             // of the view, under as many whole rows as it has room for

    // A press that chooses: what it holds on to (a cell's edge, a word, a line).
    struct Drag {
        cells::Selection of;
        int              clicks = 1;
        Point            pressed, at;  // of the rows' node
        std::uint64_t    timer = 0;
        bool             asks = false;  // with Ctrl: let go where it was, the cell is asked for
    };
    std::optional<Drag> drag_;
    // A finger down: where and when, to tell a tap; and how far its swipe has been told.
    struct Finger {
        Point   at, told;  // of the rows' node
        seconds since{0};
        bool    swipes = false;
    };
    std::optional<Finger> finger_;
    bool                unwritten_ = false;    // the text that follows is the key's, given as a key already
    Watch               window_;
    std::shared_ptr<char> there_ = std::make_shared<char>();  // while it is: what is pasted may come later
    std::string         composing_;            // what an input method is writing, not text yet
    parts::CaretBlink   blink_;

    mutable bool        stale_ = true;
    mutable Measure     measure_;
    mutable Color       ink_, behind_, chosen_ground_;
    mutable std::array<std::unordered_map<std::string, Shaped, TextHash, std::equal_to<>>, 8> shaped_;  // by bold, italic and wide
    mutable std::vector<Drawn>       drawn_;
    mutable std::vector<cells::Cell> cells_;
    mutable std::vector<Run>         runs_;
    mutable std::vector<std::string> slots_;   // the rows in view as parts of the picture, by their place
    mutable std::uint64_t            frame_ = 0, made_ = 0;
};

// A grid of a source's rows.
[[nodiscard]] Element text_grid(TextGridOptions options, std::shared_ptr<const cells::Source> source,
                                std::source_location where = std::source_location::current());

// Registers the grid with the runtime's registry, so view documents find it by its contract's name.
void register_text_grid();

}  // namespace omui
