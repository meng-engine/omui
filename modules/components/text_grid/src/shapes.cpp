module omui.ui.text_grid;

import std;
import mlibs.geom;
import mrender.vector;

namespace omui::cells {

namespace {

using mlibs::geom::CornerRadii;
using mlibs::geom::Point;
using mlibs::geom::Rect;

// How each of U+2500–U+257F leaves its middle: two bits a side — left, up, right, down, from the lowest — for no line, a
// thin one, a thick one, a double one. From the characters' names (Unicode 17); the arcs and the diagonals have none.
enum class Line : std::uint8_t { none, thin, thick, twin };
constexpr std::array<std::uint8_t, 128> arms{
    0x11, 0x22, 0x44, 0x88, 0x11, 0x22, 0x44, 0x88, 0x11, 0x22, 0x44, 0x88, 0x50, 0x60, 0x90, 0xa0,
    0x41, 0x42, 0x81, 0x82, 0x14, 0x24, 0x18, 0x28, 0x05, 0x06, 0x09, 0x0a, 0x54, 0x64, 0x58, 0x94,
    0x98, 0x68, 0xa4, 0xa8, 0x45, 0x46, 0x49, 0x85, 0x89, 0x4a, 0x86, 0x8a, 0x51, 0x52, 0x61, 0x62,
    0x91, 0x92, 0xa1, 0xa2, 0x15, 0x16, 0x25, 0x26, 0x19, 0x1a, 0x29, 0x2a, 0x55, 0x56, 0x65, 0x66,
    0x59, 0x95, 0x99, 0x5a, 0x69, 0x96, 0xa5, 0x6a, 0xa6, 0x9a, 0xa9, 0xaa, 0x11, 0x22, 0x44, 0x88,
    0x33, 0xcc, 0x70, 0xd0, 0xf0, 0x43, 0xc1, 0xc3, 0x34, 0x1c, 0x3c, 0x07, 0x0d, 0x0f, 0x74, 0xdc,
    0xfc, 0x47, 0xcd, 0xcf, 0x73, 0xd1, 0xf3, 0x37, 0x1d, 0x3f, 0x77, 0xdd, 0xff, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x01, 0x04, 0x10, 0x40, 0x02, 0x08, 0x20, 0x80, 0x21, 0x84, 0x12, 0x48,
};

// The dashes a dashed line has in a cell (0: it is whole).
constexpr int dashes_of(char32_t c) noexcept {
    if (c >= 0x2504 && c <= 0x2507) return 3;
    if (c >= 0x2508 && c <= 0x250b) return 4;
    return c >= 0x254c && c <= 0x254f ? 2 : 0;
}

// A cell in whole device pixels, and what is drawn on it given back in the list's units.
struct Pen {
    mrender::DisplayList&  list;
    Rect                   cell;
    float                  scale;
    int                    width, height, line;
    const mrender::Color&  color;

    void fill(int x0, int y0, int x1, int y1, float opacity = 1) const {
        if (x1 <= x0 || y1 <= y0) return;
        mrender::Color ink = color;
        ink.a *= opacity;
        list.fill_rect({cell.x + static_cast<float>(x0) / scale, cell.y + static_cast<float>(y0) / scale, static_cast<float>(x1 - x0) / scale,
                        static_cast<float>(y1 - y0) / scale},
                       ink, mrender::PixelAlign::device);
    }
    // The same with x and y changed about: a line down as a line across.
    void fill(bool down, int along0, int across0, int along1, int across1) const {
        if (down) fill(across0, along0, across1, along1);
        else fill(along0, across0, along1, across1);
    }
    [[nodiscard]] Point at(float x, float y) const { return {cell.x + x / scale, cell.y + y / scale}; }
};

// How far a double line's two are from the middle, and a thick one's thickness, by a thin one's.
constexpr int apart(int line) noexcept { return line + std::max(1, line / 2); }
constexpr int thick(int line) noexcept { return line * 3; }

// One arm, from its edge to the lines it meets. `down`: up or down, else left or right; `far`: toward the end of the axis
// (right, down). `same` is the arm across the middle from it, `before` and `after` the two beside it.
void arm(const Pen& pen, bool down, bool far, Line own, Line same, Line before, Line after) {
    if (own == Line::none) return;
    const int length = down ? pen.height : pen.width, breadth = down ? pen.width : pen.height;
    // The thin line's place in the middle: every other is about it, whole pixels each way.
    const int middle = (length - pen.line) / 2, across = (breadth - pen.line) / 2;
    const auto strand = [&](int offset, int thickness, int meets) {
        // `meets`: where along the axis it ends, from the middle outward, as an offset of the thin line's place.
        const int side = across + offset - (thickness - pen.line) / 2;
        if (far) pen.fill(down, middle + meets, side, length, side + thickness);
        else pen.fill(down, 0, side, middle + pen.line - meets, side + thickness);
    };
    // How far back over the middle a line goes to fill a corner with lines so thick beside it.
    const auto over = [&](Line beside) { return beside == Line::thick ? -(thick(pen.line) - pen.line) / 2 : 0; };
    const int  gap = apart(pen.line);
    if (own != Line::twin) {
        int meets = std::min(over(before), over(after));
        if (same == Line::none) {
            if (before == Line::twin && after == Line::twin) meets = gap;        // it ends on the nearer of the two
            else if (before == Line::twin || after == Line::twin) meets = -gap;  // a corner: it covers both
        }
        strand(0, own == Line::thick ? thick(pen.line) : pen.line, meets);
        return;
    }
    for (const bool second : {false, true}) {
        const Line beside = second ? after : before, other = second ? before : after;
        int        meets = 0;
        if (beside == Line::twin) meets = gap;                                 // the inside of a corner
        else if (beside != Line::none) meets = 0;                              // it ends on a single one
        else if (same == Line::none && other == Line::twin) meets = -gap;      // the outside of a corner
        else if (same == Line::none && other != Line::none) meets = over(other);
        strand(second ? gap : -gap, pen.line, meets);
    }
}

void lines(const Pen& pen, char32_t c) {
    const std::uint8_t of = arms[c - 0x2500];
    const Line         left{static_cast<std::uint8_t>(of & 3)}, up{static_cast<std::uint8_t>(of >> 2 & 3)}, right{static_cast<std::uint8_t>(of >> 4 & 3)},
        down{static_cast<std::uint8_t>(of >> 6 & 3)};
    if (const int dashes = dashes_of(c)) {
        const bool downward = left == Line::none;
        const int  length = downward ? pen.height : pen.width, breadth = downward ? pen.width : pen.height;
        const int  thickness = (downward ? up : left) == Line::thick ? thick(pen.line) : pen.line;
        const int  side = (breadth - pen.line) / 2 - (thickness - pen.line) / 2;
        // Each as long as the space after it and more, half a space before the first: the next cell goes on in step.
        for (int each = 0; each < dashes; ++each) {
            const int begin = length * each / dashes, end = length * (each + 1) / dashes, space = std::max(1, (end - begin) / 3);
            pen.fill(downward, begin + space / 2, side, end - (space - space / 2), side + thickness);
        }
        return;
    }
    arm(pen, false, false, left, right, up, down);
    arm(pen, false, true, right, left, up, down);
    arm(pen, true, false, up, down, left, right);
    arm(pen, true, true, down, up, left, right);
}

void curves(const Pen& pen, char32_t c) {
    const auto width = static_cast<float>(pen.width), height = static_cast<float>(pen.height), line = static_cast<float>(pen.line);
    // The middle of where a thin line lies: an arc meets the straight ones beside it to the pixel.
    const float   x = static_cast<float>((pen.width - pen.line) / 2) + line / 2, y = static_cast<float>((pen.height - pen.line) / 2) + line / 2;
    mrender::Path path;
    if (c >= 0x2571) {
        // A little past the corners, cut at the cell by the clip: diagonals of neighbours are one line.
        const float over = line / 2, rise = over * height / width;
        if (c != 0x2572) path.move_to(pen.at(-over, height + rise)).line_to(pen.at(width + over, -rise));
        if (c != 0x2571) path.move_to(pen.at(-over, -rise)).line_to(pen.at(width + over, height + rise));
        pen.list.push_clip(pen.cell, CornerRadii{});
    } else {
        const bool  right = c == 0x256d || c == 0x2570, below = c == 0x256d || c == 0x256e;
        const float side = right ? width : 0, end = below ? height : 0;
        const float radius = std::min(right ? width - x : x, below ? height - y : y), toward_x = right ? radius : -radius, toward_y = below ? radius : -radius;
        constexpr float kappa = 0.5522847498f;  // a quarter of a circle by one cubic
        path.move_to(pen.at(x, end)).line_to(pen.at(x, y + toward_y));
        path.cubic_to(pen.at(x, y + toward_y * (1 - kappa)), pen.at(x + toward_x * (1 - kappa), y), pen.at(x + toward_x, y));
        path.line_to(pen.at(side, y));
    }
    pen.list.stroke_path(path, {.width = line / pen.scale}, mrender::Paint::solid(pen.color));
    if (c >= 0x2571) pen.list.pop_clip();
}

void blocks(const Pen& pen, char32_t c) {
    const int  w = pen.width, h = pen.height;
    const auto eighths = [](int length, int count) { return (length * count + 4) / 8; };
    if (c == 0x2580) return pen.fill(0, 0, w, eighths(h, 4));
    if (c <= 0x2588) return pen.fill(0, eighths(h, static_cast<int>(0x2588 - c)), w, h);
    if (c <= 0x258f) return pen.fill(0, 0, eighths(w, static_cast<int>(0x2590 - c)), h);
    if (c == 0x2590) return pen.fill(eighths(w, 4), 0, w, h);
    if (c <= 0x2593) return pen.fill(0, 0, w, h, 0.25f * static_cast<float>(c - 0x2590));
    if (c == 0x2594) return pen.fill(0, 0, w, eighths(h, 1));
    if (c == 0x2595) return pen.fill(eighths(w, 7), 0, w, h);
    // Quadrants: upper left, upper right, lower left, lower right, from the lowest bit.
    static constexpr std::array<std::uint8_t, 10> quarters{4, 8, 1, 13, 9, 7, 11, 2, 6, 14};
    const std::uint8_t of = quarters[c - 0x2596];
    const int          x = eighths(w, 4), y = eighths(h, 4);
    if (of & 1) pen.fill(0, 0, x, y);
    if (of & 2) pen.fill(x, 0, w, y);
    if (of & 4) pen.fill(0, y, x, h);
    if (of & 8) pen.fill(x, y, w, h);
}

// Braille's eight dots, squares of whole pixels on a grid of two by four that goes on in the next cell.
void dots(const Pen& pen, char32_t c) {
    static constexpr std::array<std::pair<int, int>, 8> places{{{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {0, 3}, {1, 3}}};
    const int size = std::max(1, std::min(pen.width / 4, pen.height / 8));
    for (std::size_t dot = 0; dot < places.size(); ++dot) {
        if (!(c >> dot & 1)) continue;
        const int x = (pen.width * (2 * places[dot].first + 1) / 2 - size) / 2, y = (pen.height * (2 * places[dot].second + 1) / 4 - size) / 2;
        pen.fill(x, y, x + size, y + size);
    }
}

void angles(const Pen& pen, char32_t c) {
    const auto    width = static_cast<float>(pen.width), height = static_cast<float>(pen.height);
    const bool    right = c <= 0xe0b1;
    const float   from = right ? 0 : width, to = right ? width : 0;
    mrender::Path path;
    path.move_to(pen.at(from, 0)).line_to(pen.at(to, height / 2)).line_to(pen.at(from, height));
    if (c == 0xe0b0 || c == 0xe0b2) {
        path.close();
        pen.list.fill_path(path, mrender::FillRule::nonzero, mrender::Paint::solid(pen.color));
        return;
    }
    pen.list.push_clip(pen.cell, CornerRadii{});
    pen.list.stroke_path(path, {.width = static_cast<float>(pen.line) / pen.scale}, mrender::Paint::solid(pen.color));
    pen.list.pop_clip();
}

}  // namespace

bool is_shape(char32_t c) noexcept {
    return (c >= 0x2500 && c <= 0x259f) || (c >= 0x2800 && c <= 0x28ff) || (c >= 0xe0b0 && c <= 0xe0b3);
}

void draw_shape(mrender::DisplayList& list, char32_t c, const Rect& cell, float scale, int line, const mrender::Color& color) {
    const Pen pen{list, cell, scale, static_cast<int>(std::lround(cell.width * scale)), static_cast<int>(std::lround(cell.height * scale)), std::max(1, line), color};
    if (c >= 0x256d && c <= 0x2573) curves(pen, c);
    else if (c < 0x2580) lines(pen, c);
    else if (c <= 0x259f) blocks(pen, c);
    else if (c <= 0x28ff) dots(pen, c);
    else angles(pen, c);
}

}  // namespace omui::cells
