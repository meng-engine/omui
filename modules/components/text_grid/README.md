# omui.ui.text_grid

Text in cells of one size (`text_grid`): a terminal's screen and what scrolled off it, a log, a file in hexadecimal. The rows are held by whoever makes them; the grid draws them, scrolls them, lets them be chosen and copied by cells, and gives what is typed to their program.

```cpp
import omui.ui.text_grid;

auto log = std::make_shared<cells::Lines>(120);  // rows in memory; the oldest let go beyond 10,000
log->add("ready\n");
Signal<std::int64_t> changes = signal(std::int64_t{0});
Element view = text_grid({.id = "log", .label = "Log", .revision = changes, .grow = 1}, log);
log->add("another line"), changes.set(changes.peek() + 1);  // the grid looks again
```

**Why a package of its own.** The cell and its reader (`mrender.cells`) and the drawing of lines and blocks stay out of every application the base components make.

- **A source** (`cells::Source`) says how many rows there are, a number that moves whenever a row changed, and a row's cells. It is asked for rows in view alone, and for the cells of those that changed. Rows keep their numbers when the oldest go: what is chosen, and where a person reads, stays on its text. `cells::Lines` holds rows itself.
- **A cell** is `mrender.cells`' own: a grapheme, its colours, its style. A colour of no opacity is the grid's; `style::inverse` changes the two about, whosever they are. A wide grapheme is in its first cell, the next one's text empty. Shown by the terminal host, a grid gives back the cells it was given.
- **Drawn.** A cell is whole pixels of the display. Lines, blocks, Braille and the angled separators are drawn to their cell's edges, so frames and bars have no gaps whatever the font. Each row is a part of the picture: one that changed is the only one drawn again. A glyph wider than its cells is taken in to them.
- **Chosen** by a drag, by words (two clicks), by lines (three), as a rectangle (Alt), further with Shift, past the edge while it scrolls. A line cut at the width is copied as one line. What was chosen is let go when its text changes.
- **Its program** (`takes_input`) is given keys (`key`), text (`typed`) and the clipboard's (`pasted`); Tab and the arrows too. The grid keeps Ctrl+Shift or Command with C, V, A, and Shift with Insert, Page Up, Page Down, Home and End. An input method writes at the cursor. A key says whether it `writes`: its text comes as `typed`, so a program that encodes keys gives nothing twice. `takes_pointer` gives it the wheel and a finger's swipe, or all of the pointer, by cells; Shift chooses as ever. `resized` tells how many cells there is room for.
- **Asked for** (`activated`): a cell tapped, or clicked with Ctrl (Command on Apple's systems). Its program knows what is there: an address, a file.
- **Follows** its end while it is read there. Rows of other numbers altogether (a program's screen of its own, a text wrapped again) are another text: read at its end, nothing of it chosen.
- A row of keys on the screen beside it: buttons with `focusable` false leave the focus where it is.

**Label**: preview: new. Not yet: ligatures, underlines that curl or have a colour of their own, links, pictures in cells.

## Agent surface

- **Subject and addresses**: the application's interface. A row by its number, a place as `[row, column]`.
- **Observation**: the node's value is `columns`, `first`, `end`, `top`, `rows`, `cursor`, `chosen`; its text is not in the tree: `read` answers rows by their numbers (2,000 at once), `find` the next place of a text. A screen reader reads the rows in view as lines.
- **Operations and effects**: `read`, `find`, `scroll_to`, `scroll_by` read; `select`, `select_all`, `select_none` are taken back; `copy` and `paste` reach outside (the clipboard, the program) and are answered by a person.
- **Causes**: what the rows say is their program's; the origin stated is `remote`.
- **Preview and time**: none of its own.
- **Budgets and tiers**: `ui/text-grid/*` in [tests/bench](https://github.com/meng-engine/showcase/blob/main/tests/bench): 200 × 60 cells, every one new each frame.
- **What it cannot do**: type for an agent. What is written to a program is that program's operation, with its own effect.

Tests (`mcpp test -p omui.ui.text_grid`): the rows and what is chosen of them without a grid; the grid as a person, a program, an agent and a screen reader meet it; frames without gaps at three scales; the same cells in a terminal.
