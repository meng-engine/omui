// An application's manifest (`app@1`): read from its declaration; every problem said where it is, with what was meant; what an
// application is and how it runs follow from what it has; version ranges as written.
import std;
import mlibs.json;
import omui.app;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace app = omui::app;

namespace {

const std::filesystem::path data = std::filesystem::path(__FILE__).parent_path() / "data";

auto read(std::string_view fields) { return app::read_manifest(std::format(R"({{"$format":"app@1","app":{}}})", fields), "it.app.xdef.json"); }

bool says(const std::vector<mlibs::json::Problem>& problems, std::string_view pointer, std::string_view words) {
    return std::ranges::any_of(problems, [&](const mlibs::json::Problem& problem) { return problem.at == pointer && (problem.message + problem.hint).contains(words); });
}
std::string why(const std::expected<app::Manifest, std::vector<mlibs::json::Problem>>& manifest) { return manifest ? std::string() : app::to_text(manifest.error()); }
// Refused, for this reason at this place.
void refused(std::string_view fields, std::string_view pointer, std::string_view words, std::source_location at = std::source_location::current()) {
    const auto manifest = read(fields);
    expect(!manifest && says(manifest.error(), pointer, words), at) << fields << ": " << (manifest ? "taken" : why(manifest));
}

}  // namespace

static UTest cases{"omui.app.manifest", [] {
    "a manifest read from its declaration"_test = [] {
        const auto manifest = app::load_manifest(data / "timeline.app.xdef.ts");
        expect(fatal(manifest.has_value())) << (manifest ? std::string() : app::to_text(manifest.error()));
        expect(manifest->name == "animation.timeline" && manifest->version == app::Version{0, 1, 0});
        expect(manifest->role == app::Role::view && manifest->tier == app::Tier::script && manifest->has_face());
        expect(manifest->interfaces == std::vector<std::string>{"studio@1"}) << "whose places it has views for";
        expect(manifest->editors.size() == 1u && manifest->editors[0].opens == std::vector<std::string>{"timeline"});
        expect(manifest->cards.size() == 1u && manifest->cards[0].view == "ui/keys.ts");
        expect(manifest->settings.size() == 1u && manifest->settings[0].type == "duration" && manifest->settings[0].value == "0.0166");
        expect(manifest->operations == std::vector<std::string>{"timeline.*"} && manifest->effects.size() == 2u);
        expect(manifest->requirements.size() == 1u && manifest->requirements[0].name == "hanim.design" && manifest->requirements[0].admits({0, 1, 4}));
    };

    "every problem where it is: a field mistyped named with the nearest, a wrong word with the set"_test = [] {
        const auto manifest = read(R"({"name":"Bad Name","version":"1.0","entry":"main.ts","efects":["read"],"effects":["write"],"needs":{"openmui":"five","apps":["Bad@1"]},"places":{"cards":[{"id":"p","veiw":"p.ts"}],"window":[]}})");
        expect(fatal(!manifest.has_value()));
        const auto& problems = manifest.error();
        expect(says(problems, "/app/name", "lowercase")) << app::to_text(problems);
        expect(says(problems, "/app/version", "major.minor.patch"));
        expect(says(problems, "/app/efects", "effects")) << "the nearest field";
        expect(says(problems, "/app/effects/0", "openas"));
        expect(says(problems, "/app/needs/openmui", "major and minor"));
        expect(says(problems, "/app/needs/apps/0", "version range"));
        expect(says(problems, "/app/places/cards/0/veiw", "view"));
        expect(says(problems, "/app/places/window", "windows"));
        expect(std::ranges::all_of(problems, [](const mlibs::json::Problem& problem) { return problem.line > 0; })) << "each at its line";
        const auto other = app::read_manifest(R"({"$format":"view@1","app":{}})", "f");
        expect(!other && says(other.error(), "", "app")) << "another kind's snapshot is none";
    };

    "what it is follows from what it has: a design is a domain, a view a face, code alone a service; an entry that is no script a program"_test = [] {
        const auto service = read(R"({"name":"a.tool","version":"0.1.0","entry":"main.ts","acts":{"tool.run":"none"}})");
        expect(fatal(service.has_value())) << why(service);
        expect(service->role == app::Role::service && service->tier == app::Tier::script && !service->has_face() && service->acts.contains("tool.run") && service->interfaces.empty());
        const auto view = read(R"({"name":"a.view","version":"0.1.0","places":{"cards":[{"id":"c","view":"c.view.xdef.ts"}]}})");
        expect(view && view->role == app::Role::view && view->interfaces.empty()) << "a card is anybody's";
        const auto domain = read(R"({"name":"hanim.design","version":"0.1.0","entry":"main.ts","design":"meng.agent.design@1"})");
        expect(domain && domain->role == app::Role::domain);
        const auto program = read(R"({"name":"lottie.import","version":"0.1.0","entry":"bin/lottie","arguments":["--serve"],"budget":{"time":"50ms","memory":"8MB","processor":"2s"}})");
        expect(program && program->tier == app::Tier::service && program->arguments.size() == 1u && program->memory_budget == 8u * 1024 * 1024 && program->time_budget == std::chrono::milliseconds(50) && program->processor_budget == std::chrono::seconds(2));
        const auto both = read(R"({"name":"a.both","version":"0.1.0","entry":"main.ts","places":{"windows":[{"id":"w","view":"w.ts","width":300,"height":200}],"desk":{"bar":[{"id":"b","view":"b.ts"}]},"studio":{"bar":"over.ts"}}})");
        expect(fatal(both.has_value())) << why(both);
        expect(both->interfaces == std::vector<std::string>{"studio@1", "desk@1"} && both->windows[0].width == 300.0 && both->desk[0].place == "bar" && both->bar == "over.ts") << "one application, places of several products'";
        refused(R"({"name":"a.none","version":"0.1.0"})", "/app", "code or views");
        refused(R"({"name":"a.tool","version":"0.1.0","entry":"bin/tool","places":{"cards":[{"id":"p","view":"p.ts"}]}})", "/app/places", "another application's");
        refused(R"({"name":"a.tool","version":"0.1.0","entry":"main.ts","arguments":["--serve"]})", "/app/arguments", "a program's");
        refused(R"({"name":"a.tool","version":"0.1.0","entry":"main.ts","acts":["tool.run"]})", "/app/acts", "a table");
        refused(R"({"name":"a.view","version":"0.1.0","places":{"windows":[{"id":"w","view":"w.ts","width":0}]}})", "/app/places/windows/0", "logical pixels");
    };

    "its words: a key below its name in each language, an object a level of the key; English has every one"_test = [] {
        const auto tool = [](std::string_view messages) { return std::format(R"({{"name":"a.tool","version":"0.1.0","entry":"main.ts","messages":{}}})", messages); };
        const auto spoken = read(tool(R"({"en":{"title":"Notes","editor":{"notes":"Notes"}},"zh-Hans":{"title":"便笺"}})"));
        expect(fatal(spoken.has_value())) << why(spoken);
        expect(spoken->messages.at("en").at("editor.notes") == "Notes" && spoken->messages.at("zh-Hans").at("title") == "便笺");
        expect(app::title_of(*spoken, "zh_CN.UTF-8") == "便笺" && app::title_of(*spoken, "de") == "Notes" && app::title_of(*spoken) == "Notes") << "what a person calls it";
        refused(tool(R"({"zh-Hans":{"title":"便笺"}})"), "/app/messages", "English among them");
        refused(tool(R"({"en":{"title":"Notes"},"zh-Hans":{"name":"名"}})"), "/app/messages/zh-Hans", "`name`");
        refused(tool(R"({"en":{"title":3}})"), "/app/messages/en/title", "a message is a text");
    };

    "version ranges: ^ keeps the leftmost nonzero part, a version is itself, * is any"_test = [] {
        const app::Requirement caret{.name = "x", .range = "^0.1"}, pinned{.name = "x", .range = "1.2.3"}, major{.name = "x", .range = "^1.2"}, any{.name = "x", .range = "*"};
        expect(caret.admits({0, 1, 0}) && caret.admits({0, 1, 9}) && !caret.admits({0, 2, 0}) && !caret.admits({1, 1, 0}));
        expect(pinned.admits({1, 2, 3}) && !pinned.admits({1, 2, 4}));
        expect(major.admits({1, 9, 0}) && !major.admits({1, 1, 9}) && !major.admits({2, 0, 0}));
        expect(any.admits({7, 0, 0}));
        expect(!app::parse_version("1.2").has_value() && app::parse_version("10.20.30") == app::Version{10, 20, 30});
    };

    "a directory holds one application: its declaration before its snapshot; none and two are said"_test = [] {
        const auto      root = temp_dir() / "one";
        std::error_code error;
        std::filesystem::remove_all(root, error);
        std::filesystem::create_directories(root);
        const auto put = [&](std::string_view name) { std::ofstream(root / name) << "export default 1;\n"; };
        expect(!app::manifest_in(root).has_value());
        put("notes.app.xdef.json"), put("notes.app.xdef.ts"), put("main.ts");
        const auto found = app::manifest_in(root);
        expect(found && found->filename() == "notes.app.xdef.ts") << (found ? found->string() : found.error());
        put("other.app.xdef.ts");
        const auto two = app::manifest_in(root);
        expect(!two && two.error().contains("several")) << (two ? two->string() : two.error());
    };
}};
