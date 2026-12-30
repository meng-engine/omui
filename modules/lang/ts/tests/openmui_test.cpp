// A view written with the builders of `openmui` (D-598): evaluated once, it is a view document; what it uses is what it
// declares, what an event does is said, and what is an application's own is refused with what to write instead.
import std;
import omui.lang.ts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace ts = omui::lang::ts;

namespace {

std::string made(std::string_view source) {
    const auto data = ts::evaluate_source(source, "/views/find.ts");
    return data ? data->json : data.error().text();
}
bool refused(std::string_view source, std::string_view because) {
    const auto data = ts::evaluate_source(source, "/views/find.ts");
    return !data && data.error().text().contains(because);
}

}  // namespace

static UTest cases{"omui.lang.ts.openmui", [] {
    "a tree of builders is the document a person would write"_test = [] {
        const auto data = ts::evaluate_source(R"ts(
import { view, catalogPalette, tr, run } from "openmui";
export default view("find", catalogPalette({
  id: "find.field", set: "desktop", open: true, label: tr("find.label"), maxWidth: 480,
  onClosed: run("interface.close"),
}));
)ts", "/views/find.ts");
        expect(fatal(data.has_value())) << (data ? "" : data.error().text());
        expect(data->kind == "view" && data->format == "view@1");
        expect(data->json == R"({"omui":"0.1","view":{"name":"find","root":{"type":"catalog_palette","id":"find.field","props":{"set":"desktop","open":true,"label":{"tr":"find.label"},"max_width":480},"on":{"closed":[{"verb":"interface.close"}]}}}})")
            << data->json;
    };

    "signals, models and regions: what the module declares and shows, by its name"_test = [] {
        const std::string json = made(R"ts(
import { view, row, text, toolButton, given, signal, model, each, when, call, select, fmt, run, set, event, tr } from "openmui";
const state = given("state", {});
const open = signal(false, "open"), zoom = signal(1, "zoom", "double");
const places = model("workspaces");
export default view("bar", row({ id: "bar", width: "100%" }, [
  each(places, (place) => toolButton({
    label: tr("bar.workspace", { number: place.number, text: place.text }),
    selected: place.current.and(state.field("view").ne("wuxian")),
    onActivated: [run("desktop.show", { workspace: place.number, why: "asked", on: 1 }), set(open, false)],
  }, [text({ text: select(place.name.eq(""), fmt("{}", place.number), place.name) })]), (place) => place.shown),
  when(call("size", places).gt(0), text({ id: "bar.some", text: "some" }), [text({ id: "bar.none", text: tr("bar.none") })]),
  toolButton({ id: "bar.zoom", selected: open, label: fmt("{}", zoom), onChanged: set(zoom, event.value) }),
]));
)ts");
        expect(json.contains(R"js("signals":{"state":{"type":"map","provided":true},"open":{"type":"bool","value":false},"zoom":{"type":"double","value":1}},"models":{"workspaces":"row"})js")) << json;
        expect(json.contains(R"js({"for":"place","in":"workspaces","where":"place.shown","body":[{"type":"tool_button","props":{"label":{"tr":"bar.workspace","args":{"number":"place.number","text":"place.text"}},"selected":{"expr":"(place.current && (state.view != \"wuxian\"))"}},"on":{"activated":[{"verb":"desktop.show","args":{"workspace":"place.number","why":"\"asked\"","on":1}},{"set":"open","value":false}]})js")) << json;
        expect(json.contains(R"js({"if":"(size(workspaces) > 0)","then":[{"type":"text","id":"bar.some","props":{"text":"some"}}],"else":[)js")) << json;
        expect(json.contains(R"js("selected":{"signal":"open"},"label":{"expr":"format(\"{}\", zoom)"}},"on":{"changed":[{"set":"zoom","expr":"event.value"}]})js")) << json;
    };

    "an expression by its text, values that hold expressions, and functions of the file's own"_test = [] {
        const std::string json = made(R"ts(
import * as ui from "openmui";
const agents = ui.model("agents"), state = ui.given("state", {});
const words = (id: string, said: unknown, props = {}) => ui.text({ id: `watch.${id}`, text: said, style: "caption", ...props });
export default ui.view("watch", ui.column({ id: "watch" }, [
  words("nobody", ui.expr("size(agents) == 0 ? tr('watch.nobody') : 'state'")),
  ui.treeView({ id: "watch.tree", model: agents }), ui.timeline({ id: "watch.times", rows: agents, title: state.title.name }),
  ui.menu({ id: "watch.menu", items: [{ id: "a", label: ui.tr("watch.a") }, { id: "b", label: "B" }], value: { expr: "as it is" } }),
  false, null, [ui.slot("more")],
]));
)ts");
        expect(json.contains(R"js({"omui":"0.1","view":{"name":"watch","signals":{"state":{"type":"map","provided":true}},"models":{"agents":"row"},"root":)js")) << json;
        expect(json.contains(R"js("text":{"expr":"size(agents) == 0 ? tr('watch.nobody') : 'state'"},"style":"caption")js")) << json;
        expect(json.contains(R"js("items":{"expr":"[{\"id\": \"a\", \"label\": tr(\"watch.a\")}, {\"id\": \"b\", \"label\": \"B\"}]"},"value":{"value":{"expr":"as it is"}})js")) << json;
        expect(json.contains(R"js("id":"watch.tree","props":{"model":"agents"}})js")) << json;
        expect(json.contains(R"js("props":{"rows":{"expr":"agents"},"title":{"expr":"state.title.name"}})js")) << json;
        expect(json.contains(R"js({"slot":"more"}]}}})js")) << json;
    };

    "what is an application's own is refused, with what to write"_test = [] {
        const std::string_view begins = "import { view, button, signal, run, mount, model } from \"openmui\";\n";
        expect(refused(std::format("{}export default view(\"a\", button({{ id: \"a\", onActivated: () => 1 }}));", begins), "said, not run: run("));
        expect(refused(std::format("{}const n = signal(0); export default view(\"a\", button({{ text: n }}));", begins), "a view's signal has a name: signal(0, \"count\")"));
        expect(refused(std::format("{}export default view(\"a\", button(\"Go\"));", begins), "its properties are an object, button({"));
        expect(refused(std::format("{}mount(\"main\", button({{}}));", begins), "before there is a window"));
        expect(refused(std::format("{}model(\"rows\").push([1]);", begins), "before there is a window"));
        expect(refused(std::format("{}signal(0, \"n\"); signal(1, \"n\"); export default view(\"a\", button({{}}));", begins), "declared twice"));
    };

    "a file asks for the builders it names, each file its own, and the module's own names are its own"_test = [] {
        const std::string one = ts::with_builders("import { view, row, toolButton as tool, select } from \"openmui\";\nrow();");
        expect(one == "import { view, row, toolButton as tool, select } from \"openmui:with/row,toolButton\";\nrow();") << one;
        expect(ts::with_builders("import { view, sub, tr } from \"openmui\";") == "import { view, sub, tr } from \"openmui\";");
        expect(ts::with_builders("const a = 'openmui';") == "const a = 'openmui';");
        const auto module = ts::builders_module("openmui:with/row,toolButton");
        expect(module && module->contains("export const toolButton = (props, children) => element(\"tool_button\", props, children);")) << module.value_or("");
        expect(!ts::builders_module("openmui/define") && !ts::builders_module("openmui:with/a;b"));
    };
}};
