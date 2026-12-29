// omui.app.view:documents (documents.cppm).
module omui.app.view;

import std;
import mcpplibs.os;
import mlibs.ts;
import omui.lang.ts;
import omui.viewdoc;

namespace omui::app {

std::expected<std::string, std::string> read_view(const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::generic_utf8(file);
    if (name.ends_with(".json")) {
        auto text = mcpplibs::os::fs::read(file);
        if (!text) return std::unexpected(std::format("{} cannot be read", name));
        return std::move(*text);
    }
    // A program in a page evaluates a view as one in a window does.
    auto data = mlibs::ts::evaluate(file, omui::lang::ts::view_options());
    if (!data) return std::unexpected(data.error().text());
    if (data->kind != "view") return std::unexpected(std::format("{}: its default export is no view but a {}: export default view(\"notes\", column({{ … }}, [ … ]))", name, data->kind));
    return std::move(data->json);
}

bool makes_view(const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::generic_utf8(file);
    if (name.ends_with(".json")) return true;
    const auto text = mcpplibs::os::fs::read(file);
    return text && omui::lang::ts::view_source::is(*text);
}

std::string said_of(const std::vector<omui::viewdoc::Diagnostic>& diagnostics, std::string_view file) {
    std::string out;
    for (const auto& diagnostic : diagnostics) out += std::format("{}{}", out.empty() ? "" : "\n", diagnostic.text(file));
    return out;
}

}  // namespace omui::app
