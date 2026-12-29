// omui.viewdoc — view documents (`*.view.xdef.json`, view-data-files §3).
//
// A view as data: what a module written with omui's builders gives when it is
// evaluated (`ui/<name>.ts`, D-598), or a document a tool writes: for views
// another program shows, for components shared by every language, and for
// C++ applications whose interface changes without a rebuild. A document is
// checked against what is registered, with located diagnostics; it becomes
// the Elements a builder makes, so its semantic tree is the builder's; it
// reloads in place, keeping its state.
//
//     auto view = omui::viewdoc::View::load_file(rt, "ui/counter.view.xdef.json");
//     if (!view) for (auto& d : view.error()) std::println("{}", d.text());
//     view->mount(rt, "main");
export module omui.viewdoc;

export import omui.view;
export import omui.expr;
export import :document;
export import :instance;
export import :schema;
