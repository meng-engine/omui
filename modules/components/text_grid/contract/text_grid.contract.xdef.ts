// Text in cells of one size: a terminal's screen and what scrolled off it, a log, a file in hexadecimal. The rows are
// its source's (`omui::cells::Source`, given in C++), read a row at a time and only where they changed; the grid shows
// them, scrolls them, lets them be chosen and copied, and gives what is typed to whoever holds them. It knows no
// terminal's protocol: what a program's output means is a terminal's to say, in cells.
import { defineContract } from "openmui/define";

export default defineContract({
  text_grid: {
    role: "document",
    spec: "0.1",
    doc: "Text in cells of one size, a row at a time: shown, scrolled, chosen and copied; what is typed given to its program.",
    props: {
      revision: { type: "i64", default: 0, doc: "Another number whenever the source's rows, their number or its cursor changed: the grid looks at them again." },
      takes_input: {
        type: "bool",
        default: false,
        doc: "Keys and text go to its program (`key`, `typed`), Tab and the arrows too. The grid keeps the chords with Shift or Command that copy, paste and scroll.",
      },
      takes_pointer: {
        type: "enum",
        values: ["none", "wheel", "all"],
        default: "none",
        doc: "What of the pointer goes to its program (`pointed`): nothing; the wheel and a finger's swipe (it shows a screen of its own that has nothing to scroll); or presses and moves too. With Shift held, a mouse is the grid's as ever.",
      },
      family: { type: "string", default: "", doc: "The font's family; empty: the theme's for code." },
      size: { type: "f64", default: 0, doc: "The font's size, in pixels; 0: the theme's for code." },
      line_height: { type: "f64", default: 1.25, doc: "A row's height, as a multiple of the font's size, taken to whole pixels of the display." },
      follow: { type: "bool", default: true, doc: "Read at its end, it stays at its end as rows are added." },
      label: { type: "string", default: "", doc: "Its name." },
    },
    events: {
      resized: { args: { columns: "i32", rows: "i32" }, doc: "How many whole cells there is room for: at first, and whenever it changes." },
      key: {
        args: { key: "string", kind: "string", mods: "list<string>", repeat: "bool", writes: "bool" },
        doc: "A key of its program's (`takes_input`): `down` or `up`, with the modifiers held. `writes`: what it writes comes as `typed`, now or once an input method has it; else the key is all there is (Alt with a letter, where Alt writes no other).",
      },
      typed: { args: { text: "string" }, doc: "Text of its program's: typed, or written by an input method." },
      pasted: { args: { text: "string" }, doc: "Text put in from the clipboard, for its program." },
      pointed: {
        args: { kind: "string", button: "string", column: "i32", row: "i32", mods: "list<string>", turns: "f64" },
        doc: "The pointer, for its program (`takes_pointer`): `down`, `up`, `move` or `wheel` at a cell of what is in view, from 0; `turns` rows of the wheel or of a finger's swipe, down the page above 0.",
      },
      activated: {
        args: { row: "i64", column: "i32" },
        doc: "A cell was asked for: tapped, or clicked with Ctrl held (Command on Apple's systems). What is there — an address, a file — its program knows.",
      },
      chosen: { args: { any: "bool" }, coalesce: "frame", doc: "What is chosen changed: whether anything is." },
    },
    actions: {
      read: {
        effect: "read",
        args: { from: "any", to: "any" },
        doc: "The text of the rows [from, to) by their numbers, a row a line (null: those in view), and the numbers of the first and of the one after the last there are.",
      },
      find: { effect: "read", args: { text: "string", from: "any" }, doc: "The next place of a text from a row on (null: the first held), its case ignored: { row, column }; none: null." },
      scroll_to: { effect: "read", args: { row: "any" }, doc: "Puts a row at the top of the view by its number; `end`: the last ones." },
      scroll_by: { effect: "read", args: { rows: "any" }, doc: "Scrolls by rows, down above 0; `page` and `-page`: by what is in view." },
      select: {
        effect: "reversible",
        args: { from: "any", to: "any", block: "any" },
        doc: "Chooses the text between two places [row, column], or the rectangle between them (`block`).",
      },
      select_all: { effect: "reversible", doc: "Chooses every row there is." },
      select_none: { effect: "reversible", doc: "Chooses nothing." },
      copy: { effect: "external", answer: "yes", doc: "Puts what is chosen on the clipboard (`read` answers rows and touches nothing)." },
      paste: { effect: "external", answer: "yes", doc: "Gives the clipboard's text to its program (`pasted`)." },
    },
    keys: {
      "Ctrl+Shift+C": "copy",
      "Meta+C": "copy",
      "Ctrl+C": "copy",
      "Ctrl+Shift+V": "paste",
      "Meta+V": "paste",
      "Shift+Insert": "paste",
      "Ctrl+Shift+A": "select_all",
      "Meta+A": "select_all",
      "Ctrl+A": "select_all",
      "Shift+PageUp": "scroll_by(-page)",
      "Shift+PageDown": "scroll_by(page)",
      "Shift+Home": "scroll_to(0)",
      "Shift+End": "scroll_to(end)",
      PageUp: "scroll_by(-page)",
      PageDown: "scroll_by(page)",
      Home: "scroll_to(0)",
      End: "scroll_to(end)",
      Up: "scroll_by(-1)",
      Down: "scroll_by(1)",
      Escape: "select_none",
    },
    parts: { row: {}, cursor: {}, composing: {} },
  },
});
