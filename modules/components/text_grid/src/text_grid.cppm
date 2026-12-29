// omui.ui.text_grid — text in cells of one size, as a component.
//
//     auto log = std::make_shared<omui::cells::Lines>(120);
//     log->add("ready\n");
//     omui::text_grid({.id = "log", .label = "Log", .revision = changes, .grow = 1}, log);
//
// A terminal's screen and what scrolled off it, a log, a file in hexadecimal: the rows are a source's, read a row at a
// time and only where they changed; the grid draws them, scrolls them (the scroll view's, its glide and its bar), lets
// them be chosen and copied by cells, shows a cursor and what an input method is writing at it, and gives keys, text and
// the pointer to whoever holds the rows. It knows no terminal's protocol.
export module omui.ui.text_grid;

export import :source;
export import :shapes;
export import :text_grid_contract;
export import :view;
