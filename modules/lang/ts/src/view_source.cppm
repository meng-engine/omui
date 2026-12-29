// omui.lang.ts:view_source — a view written with builders (D-598), changed as its document is: where in the module a pointer of
// the document is written, and a value of the document as the builders write it.
//
//     at(text, "/view/root/children/0/props/max_width")   →  "/(1/(1/0/(0/maxWidth"   (mlibs.ts:source's, through the calls)
//     written({"expr": "row.done"})                       →  expr("row.done")
//     written({"type": "text", "props": {"text": "Hi"}})  →  text({ text: "Hi" })
//
// A tree is followed through the builders of "openmui", `when`, `each` and the `const` a part of it is named by. What a
// function of the module's own makes is computed: it is placed there, and changed there by whoever writes it.
export module omui.lang.ts:view_source;

import std;
import mlibs.json;

export namespace omui::lang::ts::view_source {

// Whether a module's text is such a view: it takes `view` from "openmui".
[[nodiscard]] bool is(std::string_view text);

// The pointer of mlibs.ts:source for one of the document's. Error: nothing is written for it (a name its evaluation gives, what
// a function of the module's makes), with where.
[[nodiscard]] std::expected<std::string, std::string> at(std::string_view text, std::string_view pointer);

// The text with room for what is at the pointer: a builder without properties, or without children, given an empty one; a
// constant for a signal it has not.
[[nodiscard]] std::string with_room(std::string text, std::string_view pointer);

// A value of the document's at a pointer, as code: an element its builder's call, a binding what makes it. `text`: the module,
// whose signals are known by the names its constants have.
[[nodiscard]] std::expected<std::string, std::string> written(std::string_view text, std::string_view pointer, const mlibs::json::Node& value);

// An element's code under another id. None: its id is not written in it.
[[nodiscard]] std::optional<std::string> with_id(std::string_view code, std::string_view id);

// The module importing every name of "openmui" its code calls.
[[nodiscard]] std::string with_imports(std::string text);

}  // namespace omui::lang::ts::view_source
