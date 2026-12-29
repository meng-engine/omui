// omui.ui.text_grid:shapes — the characters that are drawing, not writing.
//
// Lines, blocks and the like (U+2500–U+259F, Braille's dots, the angled separators of U+E0B0–U+E0B3) are drawn to the
// edges of their cell in whole device pixels, so a frame's corner meets its sides and a bar has no seams, whatever the
// font, its size and the height of a row. A font's glyphs of them fit no cell but its own.
export module omui.ui.text_grid:shapes;

import std;
import mrender.vector;

export namespace omui::cells {

// Whether a character is one of them.
[[nodiscard]] bool is_shape(char32_t character) noexcept;
// Draws it over `cell`, whose corners are on whole pixels of a device with `scale` of them a unit; `line` device
// pixels: how thick a thin line is.
void draw_shape(mrender::DisplayList& list, char32_t character, const mrender::Rect& cell, float scale, int line, const mrender::Color& color);

}  // namespace omui::cells
