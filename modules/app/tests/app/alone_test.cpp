// One application alone (omui.app:apps, :running): the example started from its directory, its operations answered by its
// code to a person and an agent alike, its state kept in a file and there again; its files read anew with what it holds
// staying; what asks more than it declares, or needs another, refused with the way out.
import std;
import omui.app;
import meng.agent;
import openas;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace app = omui::app;
namespace os = mcpplibs::os;
namespace fs = std::filesystem;

namespace {

// The example, copied to where a test may change it.
fs::path tally(std::string_view name) {
    const auto      to = temp_dir() / name;
    std::error_code error;
    fs::remove_all(to, error);
    fs::create_directories(to);
    fs::copy(fs::path(std::source_location::current().file_name()).parent_path().parent_path().parent_path() / "examples" / "tally", to / "tally", fs::copy_options::recursive);
    return to / "tally";
}
std::string asks(app::Apps& apps, std::string_view request) {
    agent::SubjectSession session(apps.subjects(), {.actor = {openas::Kind::agent, "ada", {}}});
    std::string           out;
    for (const std::string& line : agent::answer_to(session, request).records) out += line;
    return out;
}
void changed(const fs::path& file, std::string_view from, std::string_view to) {
    std::string text = os::fs::read(file).value_or("");
    const auto  at = text.find(from);
    expect(fatal(at != std::string::npos)) << from;
    text.replace(at, from.size(), to);
    expect(fatal(os::fs::write_atomic(file, text).has_value()));
}

}  // namespace

static UTest cases{"omui.app.alone", [] {
    "an application's code behind its operations; what it holds is kept, and there at its next start"_test = [] {
        const auto directory = tally("alone");
        const auto kept = directory.parent_path() / "kept";
        std::vector<std::string> told;
        {
            const auto alone = app::Alone::start(directory, kept);
            expect(fatal(alone.has_value())) << (alone ? "" : alone.error());
            (*alone)->on_state_of([&](std::string_view name) { told.emplace_back(name); });
            expect((*alone)->app().name == "tally" && (*alone)->subjects().size() == 1u);
            expect(asks(**alone, R"({"op":"tally.add","by":3})").contains(R"("count":3)"));
            expect(told == std::vector<std::string>{"tally"}) << "its state is another";
            expect((*alone)->state_of("tally").value_or("").contains(R"("count":3)") && !(*alone)->state_of("other"));
            expect((*alone)->unsaved() == 1u);
            // Written once two looks find it the same.
            for (int look = 0; look < 3 && (*alone)->unsaved(); ++look) (void)(*alone)->poll();
            expect((*alone)->unsaved() == 0u);
            expect(asks(**alone, R"({"op":"tally.add","by":1})").contains(R"("count":4)"));
            (*alone)->save();
        }
        const auto again = app::Alone::start(directory, kept);
        expect(fatal(again.has_value())) << (again ? "" : again.error());
        expect((*again)->state_of("tally").value_or("").contains(R"("count":4)")) << (*again)->state_of("tally").value_or("");
    };

    "its files read anew while it runs, what it holds staying; one that does not run leaves it as it was"_test = [] {
        const auto directory = tally("reload");
        const auto alone = app::Alone::start(directory);
        expect(fatal(alone.has_value())) << (alone ? "" : alone.error());
        int others = 0;
        (*alone)->on_apps([&] { ++others; });
        (void)asks(**alone, R"({"op":"tally.add","by":2})");
        changed(directory / "main.ts", "now.count + by", "now.count + 10 * by");
        const auto read = (*alone)->reload();
        expect(read.has_value() && others == 1) << (read ? "" : read.error());
        expect(asks(**alone, R"({"op":"tally.add","by":1})").contains(R"("count":12)"));
        changed(directory / "main.ts", "let now", "let let");
        const auto broken = (*alone)->reload();
        expect(!broken && others == 1);
        expect(asks(**alone, R"({"op":"tally.add","by":1})").contains(R"("count":22)")) << "it runs as it was";
    };

    "an operation beyond what it declares is refused, and so is one it has no code for; what needs another says so"_test = [] {
        auto directory = tally("beyond");
        changed(directory / "tally.app.xdef.ts", R"(effects: ["read", "reversible"])", R"(effects: ["read"])");
        const auto beyond = app::Alone::start(directory);
        expect(!beyond && beyond.error().contains("tally.add") && beyond.error().contains("reversible")) << (beyond ? "it runs" : beyond.error());
        directory = tally("uncoded");
        changed(directory / "main.ts", R"(operation("tally.reset")", R"(operation("tally.again")");
        const auto uncoded = app::Alone::start(directory);
        expect(!uncoded && uncoded.error().contains("tally.")) << (uncoded ? "it runs" : uncoded.error());
        directory = tally("needy");
        changed(directory / "tally.app.xdef.ts", R"(version: "0.1.0",)", R"(version: "0.1.0", needs: { apps: ["hanim.design@^0.1"] },)");
        const auto needy = app::Alone::start(directory);
        expect(!needy && needy.error().contains("hanim.design")) << (needy ? "it runs" : needy.error());
    };

    "its code has the language alone: a file outside its directory, a loop that does not end, each said"_test = [] {
        const auto directory = temp_dir() / "sandbox";
        std::error_code error;
        fs::remove_all(directory, error);
        fs::create_directories(directory);
        const auto write = [&](std::string_view name, std::string_view text) { (void)os::fs::write_atomic(directory / name, text); };
        write("outside.ts", R"(import { secret } from "/etc/passwd"; export const x = secret;)");
        const auto outside = app::ScriptContext::open(directory / "outside.ts", {});
        expect(!outside && outside.error().contains("no files, network or processes")) << (outside ? "" : outside.error());
        write("loop.ts", R"(import { operation } from "omui/app"; operation("spin", () => { for (;;) {} });)");
        auto loop = app::ScriptContext::open(directory / "loop.ts", {}, {.time = std::chrono::milliseconds(50)});
        expect(fatal(loop.has_value())) << (loop ? "" : loop.error());
        const auto spun = (*loop)->call("spin", "{}");
        expect(!spun && spun.error().contains("ran out of its time")) << (spun ? *spun : spun.error());
        // A call that calls itself without end is out of its stack, said; the script serves what is asked next.
        write("deep.ts", R"(import { operation } from "omui/app"; const down = (n) => 1 + down(n + 1); operation("dive", () => down(0)); operation("float", () => 1);)");
        auto deep = app::ScriptContext::open(directory / "deep.ts", {});
        expect(fatal(deep.has_value())) << (deep ? "" : deep.error());
        for (int time = 0; time < 2; ++time) {
            const auto dived = (*deep)->call("dive", "{}");
            expect(!dived && dived.error().contains("Maximum call stack size exceeded")) << (dived ? *dived : dived.error());
        }
        expect((*deep)->call("float", "{}").has_value());
        write("clock.ts", R"(export const now = typeof Date;)");
        expect(app::ScriptContext::open(directory / "clock.ts", {}).has_value()) << "no clock, and no failure for asking";
    };
}};
