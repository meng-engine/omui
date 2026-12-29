// omui.app:declared — a declaration in TypeScript evaluated to its snapshot. This package owns the kind `app@1` (xdef),
// defined by `omui/define` (`defineApp`); a package with a kind of its own gives its define module beside.
export module omui.app:declared;

import std;
import mlibs.json;
import mlibs.ts;

export namespace omui::app {

// The define module's JavaScript: `defineApp`.
[[nodiscard]] std::string define_module();

// A declaration's snapshot: `<name>.<kind>.xdef.ts` evaluated, or a `….xdef.json` read as it is; `kind` is the one it
// must be. `beside`: the define modules it may import too, the first the one its kind is from (none: `omui/define`).
// Error: the problems, at the file's place.
[[nodiscard]] std::expected<std::string, std::vector<mlibs::json::Problem>> declared_snapshot(const std::filesystem::path& file, std::string_view kind, mlibs::ts::DataOptions beside = {});

}  // namespace omui::app
