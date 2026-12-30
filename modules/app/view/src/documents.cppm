// omui.app.view:documents — an application's view as the document it is: evaluated from its declaration, ready for
// omui.viewdoc. Where it stands and what it is given is the program's whose place it is.
export module omui.app.view:documents;

import std;
import omui.viewdoc;

export namespace omui::app {

// A view document's JSON: what its module's `view(…)` gives, evaluated once (D-598), or its snapshot (`….json`); why it is
// none.
[[nodiscard]] std::expected<std::string, std::string> read_view(const std::filesystem::path& file);
// Whether a window's file makes a view, rather than being a script that runs.
[[nodiscard]] bool makes_view(const std::filesystem::path& file);
// What is wrong with one, a line each, at its place in the file.
[[nodiscard]] std::string said_of(const std::vector<omui::viewdoc::Diagnostic>& diagnostics, std::string_view file);

}  // namespace omui::app
