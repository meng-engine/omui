// omui app … : an application by its own description packed as one signed file, installed for this person, listed, replaced,
// gone back to and taken away; what `omui run` says of a name that is none. The very program, its person's data elsewhere.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import omui.core;

using namespace mcpplibs::mtest;
using namespace omui;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;

namespace {

struct Ran {
    int code;
    std::string out, err;
    Value data() const {
        std::istringstream lines(out);
        for (std::string line; std::getline(lines, line);)
            if (const auto record = parse_json(line); record && record->get("kind") && record->get("kind")->as_string() == "data") return *record->get("data");
        return Value{};
    }
};
// The program, this directory the person's.
Ran asks(const fs::path& person, std::vector<std::string> args) {
    const auto program = os::env::get("MCPP_BIN_OMUI");
    expect(fatal(program.has_value())) << "mcpp test says where the package's programs are";
    os::process::spawn_options options;
    options.program = *program;
    options.args = std::move(args);
    options.env = {{"XDG_DATA_HOME", os::fs::utf8(person)}};
    const auto done = os::process::run(std::move(options));
    return done ? Ran{done->status.shell_code(), done->out, done->err} : Ran{-1, {}, done.error().message()};
}
std::string text_of(const Value& value, std::string_view key) { return value.get(key) ? std::string(value.get(key)->as_string()) : std::string(); }

}  // namespace

static UTest cases{"cli.application", [] {
    "packed, installed by its name, the next version over it, gone back to, taken away"_test = [] {
        const fs::path root = temp_dir() / "application";
        std::error_code error;
        fs::remove_all(root, error);
        fs::create_directories(root);
        const auto invoke = [&](std::vector<std::string> args) { return asks(root / "data", std::move(args)); };
        const fs::path tally = fs::path(std::source_location::current().file_name()).parent_path().parent_path().parent_path().parent_path().parent_path() / "modules" / "app" / "examples" / "tally";
        fs::copy(tally, root / "tally", fs::copy_options::recursive);
        expect(fatal(os::fs::write(root / "key.hex", std::string(63, '0') + "1").has_value()));
        const auto packs = [&](std::string_view as) {
            return invoke({"app", "pack", "--dir", os::fs::utf8(root / "tally"), "--key", os::fs::utf8(root / "key.hex"), "--out", os::fs::utf8(root / as)});
        };
        const auto first = packs("first.bundle");
        expect(fatal(first.code == 0)) << first.out << first.err;
        expect(text_of(first.data(), "name") == "tally" && text_of(first.data(), "version") == "0.1.0" && text_of(first.data(), "publisher").size() == 64u) << first.out;
        const auto placed = invoke({"app", "install", os::fs::utf8(root / "first.bundle")});
        expect(fatal(placed.code == 0)) << placed.out << placed.err;
        expect(!invoke({"app", "install", os::fs::utf8(root / "first.bundle")}).data().get("name")) << "it is there already";
        expect(text_of(invoke({"app", "list"}).data(), "version") == "0.1.0");
        expect(text_of(placed.data(), "at") == os::fs::utf8(root / "data" / "omui" / "applications" / "tally" / "0.1.0")) << placed.out;

        const auto file = root / "tally" / "tally.app.xdef.ts";
        std::string text = os::fs::read(file).value_or("");
        text.replace(text.find("0.1.0"), 5, "0.2.0");
        expect(fatal(os::fs::write(file, text).has_value()));
        expect(packs("next.bundle").code == 0);
        const auto next = invoke({"app", "install", os::fs::utf8(root / "next.bundle")});
        expect(next.code == 0 && text_of(next.data(), "version") == "0.2.0" && text_of(next.data(), "before") == "0.1.0") << next.out;
        expect(text_of(invoke({"app", "back", "tally"}).data(), "version") == "0.1.0");

        // One that does not run is not installed.
        expect(fatal(os::fs::write(root / "tally" / "main.ts", "throw new Error(\"no\");\n").has_value()));
        text.replace(text.find("0.2.0"), 5, "0.3.0");
        expect(fatal(os::fs::write(file, text).has_value()));
        expect(packs("broken.bundle").code == 0);
        const auto broken = invoke({"app", "install", os::fs::utf8(root / "broken.bundle")});
        expect(broken.code != 0 && text_of(invoke({"app", "list"}).data(), "version") == "0.1.0") << broken.out;
        expect(invoke({"app", "remove", "tally"}).code == 0 && !fs::exists(root / "data" / "omui" / "applications" / "tally"));
        expect(invoke({"app", "back", "tally"}).code != 0);
    };

    "a name that is no application's is said, with where to look"_test = [] {
        const auto none = asks(temp_dir() / "nobody", {"run", "nowhere"});
        expect(none.code != 0 && (none.out + none.err).contains("`nowhere`") && (none.out + none.err).contains("omui app list")) << none.out << none.err;
    };
}};
