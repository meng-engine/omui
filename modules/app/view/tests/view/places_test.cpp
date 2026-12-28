// What stands at a program's places (omui.app.view:places): one application, the same files, in a window and as a card. Its view
// shows what its code says of itself, a press asks its operation as an agent's request does, a view written anew shows with
// the state kept, and one that would not be shown is told, nothing changed.
import std;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import meng.agent;
import openas;
import omui.app.view;
import omui.ui.base;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace fs = std::filesystem;
namespace app = omui::app;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

// The example application, copied to where a test may change it, alone in a program.
struct Stands {
    fs::path                             directory = mcpplibs::mtest::temp_dir() / "tally";
    Headless                             window{HeadlessOptions{.size = {360, 220}, .fonts = &fonts()}};
    std::unique_ptr<app::Alone>          alone;
    std::unique_ptr<app::Places>         places;
    std::vector<std::string>             troubles;

    explicit Stands(std::string_view place) {
        register_base_components();
        std::error_code failed;
        fs::remove_all(directory, failed);
        fs::copy(fs::path(std::source_location::current().file_name()).parent_path().parent_path().parent_path().parent_path() / "examples" / "tally", directory, fs::copy_options::recursive);
        auto started = app::Alone::start(directory);
        expect(fatal(started.has_value())) << (started ? "" : started.error());
        alone = std::move(*started);
        places = std::make_unique<app::Places>(window.runtime(), *alone, app::PlacesOptions{.which = {std::string(place)}, .gives = {}, .models = {}, .asks = {}, .trouble = [this](std::string what) { troubles.push_back(std::move(what)); }});
        window.mount("main", dynamic([this, place = std::string(place)] { return places->at(place); }));
        (void)window.settle();
    }
    // The node called so, wherever it stands.
    std::optional<spec::SemanticNode> node(std::string_view id) {
        for (auto& one : window.tree().snapshot().nodes)
            if (one.id.ends_with(id)) return std::move(one);
        return std::nullopt;
    }
    std::string shown(std::string_view id) {
        const auto one = node(id);
        return one ? one->name : "nothing is called so";
    }
    bool press(std::string_view id) {
        const auto one = node(id);
        return one && window.click(one->id);
    }
    bool ask(std::string_view request) {
        meng::agent::SubjectSession session(alone->subjects(), {.actor = {openas::Kind::agent, "ada", {}}});
        return std::ranges::any_of(meng::agent::answer_to(session, request).records, [](const std::string& line) { return line.contains(R"("exitCode":0)"); });
    }
};

}  // namespace

static UTest cases{"omui.app.view.places", [] {
    for (const std::string_view place : {"windows", "cards"})
        test(std::format("one application's view at `{}` shows its code's state; a person's press and an agent's request do the same", place)) = [place] {
            Stands at{place};
            expect(fatal(at.troubles.empty())) << (at.troubles.empty() ? std::string() : at.troubles.front());
            expect(at.shown("tally.count") == "0" && at.shown("tally.left") == "10 to go") << at.shown("tally.count") << " " << at.shown("tally.left");
            expect(at.press("tally.more"));
            (void)at.window.settle();
            expect(at.shown("tally.count") == "1" && at.shown("tally.left") == "9 to go") << at.shown("tally.count");
            expect(at.ask(R"({"op":"tally.add","by":9})"));
            (void)at.window.settle();
            expect(at.shown("tally.count") == "10" && at.shown("tally.left") == "Done") << at.shown("tally.count");
        };
    "a view written anew stands at the next frame, what its code holds kept; one that names what is not there is refused"_test = [] {
        Stands at{"windows"};
        expect(at.ask(R"({"op":"tally.add","by":3})"));
        const fs::path file = at.directory / "ui" / "tally.view.xdef.ts";
        const std::string was = mcpplibs::os::fs::read(file).value_or("");
        std::string       now = was;
        now.replace(now.find("format('{}', own.count)"), std::string_view("format('{}', own.count)").size(), "format('{} so far', own.count)");
        expect(mcpplibs::os::fs::write_atomic(file, now).has_value() && at.alone->reload().has_value());
        (void)at.window.settle();
        expect(at.shown("tally.count") == "3 so far") << at.shown("tally.count");
        now = was;
        now.replace(now.find("own: {"), std::string_view("own: {").size(), "weather: { type: \"map\", provided: true }, own: {");
        expect(mcpplibs::os::fs::write_atomic(file, now).has_value());
        const auto wrong = at.places->shows(at.alone->app(), at.directory);
        expect(!wrong && wrong.error().contains("weather")) << (wrong ? "it would be shown" : wrong.error());
        expect(at.shown("tally.count") == "3 so far");
    };
}};
