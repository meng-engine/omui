// A view's code changed as its document is (D-598, omui.lang.ts:view_source): a pointer of the document followed through the
// builders, a value of the document written as they write it, and what the module needs for it imported.
import std;
import mlibs.json;
import omui.lang.ts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace ts = omui::lang::ts;
namespace views = omui::lang::ts::view_source;
namespace source = mlibs::ts::source;

namespace {

constexpr std::string_view bar = R"ts(import { view, row, text, toolButton, given, model, each, when, run, set, tr, call } from "openmui";

const state = given("state", {});
const open = given("open", "");
const words = (id: string, said: string) => text({ id, text: said });

const clock = text({ id: "bar.time", text: state.time });

export default view("bar", row({ id: "bar", gap: 4 }, [
  each("places", (place) => toolButton({ label: tr("bar.place", { number: place.number }), onActivated: run("desktop.show", { workspace: place.number }) }, [text({ text: place.name })])),
  when(call("size", model("places")).gt(4), words("bar.many", "many"), [text({ text: "few" })]),
  toolButton({ id: "bar.find", selected: open, onActivated: [run("interface.open"), set(open, "find")] }),
  clock,
  row([text({ id: "bar.end" })]),
]));
)ts";

std::string written(std::string_view text, std::string_view pointer) {
    const auto at = views::at(text, pointer);
    return at ? std::string(source::written_at(text, *at).value_or("nothing at " + *at)) : "refused: " + at.error();
}
// Half of what a script has (mlibs.ts, script_stack): an engine built unoptimised takes more of it on one system than another.
const std::size_t small_stack = mlibs::ts::script_stack() / 2;
std::string json_of(std::string_view text) {
    const auto data = ts::evaluate_source(text, "/views/bar.ts");
    return data ? data->json : data.error().text();
}
// As a designed change does it: room made, the value written there, what it calls imported.
std::string changed(std::string_view text, std::string_view pointer, std::string_view value) {
    const std::string with = views::with_room(std::string(text), pointer);
    const auto read = mlibs::json::Document::parse(value, "value");
    const auto at = views::at(with, pointer);
    const auto code = views::written(with, pointer, read->root());
    if (!at || !code) return at ? code.error() : at.error();
    auto out = source::set(with, *at, *code, true);
    return out ? views::with_imports(std::move(*out)) : out.error();
}
std::string at(std::string_view json, std::string_view pointer) {
    const auto read = mlibs::json::Document::parse(json, "view");
    return read ? read->root().at(pointer).dump() : std::string(json);
}

}  // namespace

static UTest cases{"omui.lang.ts.view_source", [] {
    "a pointer of the document is where its builder says it"_test = [] {
        expect(views::is(bar) && !views::is("import { row } from \"openmui\";") && !views::is("export const view = 1;"));
        expect(written(bar, "/view/name") == "\"bar\"" && written(bar, "/view/root/props/gap") == "4" && written(bar, "/view/root/id") == "\"bar\"");
        expect(written(bar, "/view/root/children/0/in") == "\"places\"" && written(bar, "/view/root/children/0/body/0/props/label/tr") == "\"bar.place\"");
        expect(written(bar, "/view/root/children/0/body/0/on/activated/0/args/workspace") == "place.number") << written(bar, "/view/root/children/0/body/0/on/activated/0/args/workspace");
        expect(written(bar, "/view/root/children/0/body/0/children/0/props/text") == "place.name");
        expect(written(bar, "/view/root/children/1/if") == "call(\"size\", model(\"places\")).gt(4)" && written(bar, "/view/root/children/1/else/0") == "text({ text: \"few\" })");
        expect(written(bar, "/view/root/children/2/on/activated/1/set") == "open" && written(bar, "/view/root/children/2/on/activated/1/value") == "\"find\"");
        expect(written(bar, "/view/root/children/3/id") == "\"bar.time\"") << "a part with a name of its own: " << written(bar, "/view/root/children/3/id");
        expect(written(bar, "/view/root/children/4/children/0/id") == "\"bar.end\"") << "a builder given its children alone";
    };

    "what a function of the module's own makes is changed there"_test = [] {
        const std::string why = written(bar, "/view/root/children/1/then/0/props/text");
        expect(why.contains("refused") && why.contains("11:") && why.contains("words(\"bar.many\"")) << why;
        expect(written(bar, "/view/models/places").contains("a model is what an `each` shows"));
        expect(written(bar, "/view/signals/open") == "given(\"open\", \"\")") << "a signal is the constant that declares it";
    };

    "a value of the document is written as the builders have it, and the document has it"_test = [] {
        const auto holds = [](std::string_view pointer, std::string_view value) {
            const std::string text = changed(bar, pointer, value), json = json_of(text);
            expect(at(json, pointer) == value) << pointer << "\n" << text << "\n" << json;
            return text;
        };
        holds("/view/root/props/gap", "8");
        expect(holds("/view/root/props/max_width", "480").contains("row({ id: \"bar\", gap: 4, maxWidth: 480 }"));
        expect(holds("/view/root/children/2/props/label", R"({"tr":"bar.find"})").contains("label: tr(\"bar.find\")"));
        expect(changed(bar, "/view/root/children/2/props/selected", R"({"expr":"open == 'find'"})").contains("selected: expr(\"open == 'find'\")"));
        expect(changed(bar, "/view/root/children/2/props/selected", R"({"expr":"open == 'find'"})").contains("tr, call, expr } from \"openmui\"")) << "what is new is imported";
        holds("/view/root/children/3/props/color", "\"text_muted\"");
        holds("/view/root/children/4/props/gap", "2");  // it had no properties
        holds("/view/root/children/3/children", R"([{"type":"icon","id":"bar.icon","props":{"name":"clock"}}])");
        holds("/view/root/children/2/on/activated", R"([{"verb":"interface.close"}])");
        holds("/view/root/children/2/on/right_pressed", R"([{"set":"open","value":"menu"},{"verb":"note.add","args":{"at":"place.at","large":true}}])");
        expect(holds("/view/signals/zoom", R"({"type":"double","value":1})").contains("const open = given(\"open\", \"\");\nconst zoom = signal(1, \"zoom\", \"double\");\n"));
        expect(holds("/view/root/children/2/type", "\"button\"").contains("  button({ id: \"bar.find\""));
        holds("/view/root/children/0/where", "\"(place.windows > 0)\"");
    };

    "a view nested deep is its document on a small stack"_test = [] {
        const auto data = ts::evaluate_source("import { each, row, text, view, when, given } from \"openmui\";\n"
                                              "const open = given(\"open\", false);\nlet one = text({ text: \"last\" });\n"
                                              "for (let level = 0; level < 16; ++level) one = row([when(open, [each(\"places\", (place) => row([text({ text: place.name }), one]))], [text({ text: \"shut\" })])]);\n"
                                              "export default view(\"deep\", one);\n", "/views/deep.ts", {.stack_bytes = small_stack});
        expect(fatal(data.has_value())) << (data ? "" : data.error().text());
        std::string pointer = "/view/root";
        for (int level = 0; level < 16; ++level) pointer += "/children/0/then/0/body/0/children/1";
        expect(at(data->json, pointer + "/props/text") == "\"last\"" && at(data->json, "/view/root/children/0/else/0/props/text") == "\"shut\"");
        expect(at(data->json, "/view/models/places") == "\"row\"");
    };

    "an element of every kind goes in as code"_test = [] {
        const std::string value = R"js({"type":"column","id":"bar.new","props":{"gap":4,"background":"surface"},"on":{"press":[{"verb":"interface.open","args":{"view":"\"find\""}}]},"children":[{"if":"(open == \"\")","then":[{"type":"text","props":{"text":"a"}}],"else":[{"slot":"rest"}]},{"for":"who","in":"agents","body":[{"type":"avatar","props":{"name":{"expr":"(who.name)"}}}]}]})js";
        const auto at_list = views::at(bar, "/view/root/children");
        const auto read = mlibs::json::Document::parse(value, "value");
        const auto code = views::written(bar, "/view/root/children/1", read->root());
        expect(fatal(at_list && code)) << (code ? "" : code.error());
        const auto text = source::insert(bar, *at_list, 1, *code);
        expect(fatal(text.has_value())) << (text ? "" : text.error());
        const std::string json = json_of(views::with_imports(*text));
        expect(at(json, "/view/root/children/1/on") == R"js({"press":[{"verb":"interface.open","args":{"view":"\"find\""}}]})js") << json << "\n" << *code;
        expect(at(json, "/view/root/children/1") == value) << json;
        expect(json.contains(R"("models":{"places":"row","agents":"row"})")) << json;
    };
}};
