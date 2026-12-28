// An application by its own description (`app@1`), alone in the player: the very program, asked as a person starts it — a window
// drawn from its view document, one from a script of its own, and one an mcpp.toml names in a line; what cannot stand alone
// said with the way out.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.image;

using namespace mcpplibs::mtest;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;

namespace {

fs::path fresh(std::string_view name) {
    const auto      to = temp_dir() / name;
    std::error_code error;
    fs::remove_all(to, error);
    fs::create_directories(to);
    return to;
}
void put(const fs::path& file, std::string_view text) {
    fs::create_directories(file.parent_path());
    expect(fatal(os::fs::write_atomic(file, text).has_value())) << file.string();
}
fs::path tally(const fs::path& beside) {
    fs::copy(fs::path(std::source_location::current().file_name()).parent_path().parent_path().parent_path().parent_path() / "modules" / "app" / "examples" / "tally", beside / "tally", fs::copy_options::recursive);
    return beside / "tally";
}
std::expected<mlibs::image::Image, std::string> picture(std::string_view bytes) { return mlibs::image::decode_png({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}); }
struct Ran {
    int         code = -1;
    std::string said;
};
// The program on it, headless, a picture of its window kept; what it would keep of a person's stays in `root`.
Ran plays(const fs::path& root, const fs::path& what, const fs::path& kept, std::vector<std::string> more = {}) {
    const auto program = os::env::get("MCPP_BIN_OMUI_PLAYER");
    expect(fatal(program.has_value())) << "mcpp test says where the package's programs are";
    os::process::spawn_options options;
    options.program = *program;
    options.args = {"--manifest", os::fs::utf8(what), "--headless", "--no-agent", "--png", os::fs::utf8(kept)};
    options.args.append_range(std::move(more));
    options.env = {{"XDG_DATA_HOME", os::fs::utf8(root / "data")}};
    const auto done = os::process::run(std::move(options));
    return done ? Ran{done->status.shell_code(), done->out + done->err} : Ran{-1, done.error().message()};
}

}  // namespace

static UTest cases{"omui.entry.player.described", [] {
    "a directory, its file, and the mcpp.toml that names it: one window, its first size, drawn"_test = [] {
        const auto root = fresh("described");
        const auto app = tally(root);
        put(root / "named" / "mcpp.toml", "[package]\nname = \"named\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\napp = \"../tally/tally.app.xdef.ts\"\n");
        std::vector<std::string> pictures;
        for (const auto& [what, name] : {std::pair{app, "directory.png"}, {app / "tally.app.xdef.ts", "file.png"}, {root / "named" / "mcpp.toml", "named.png"}}) {
            const auto ran = plays(root, what, root / name);
            expect(fatal(ran.code == 0)) << name << ": " << ran.said;
            pictures.push_back(os::fs::read(root / name).value_or(""));
            const auto drawn = picture(pictures.back());
            expect(fatal(drawn.has_value())) << name;
            expect(drawn->width == 360 && drawn->height == 220) << drawn->width << "x" << drawn->height;
        }
        expect(pictures[0] == pictures[1] && pictures[0] == pictures[2]) << "the same whichever way it is said";
        // Its ground is light, and dark where the person has it so.
        const auto dark = plays(root, app, root / "dark.png", {"--dark"});
        const auto night = picture(os::fs::read(root / "dark.png").value_or("")), day = picture(pictures[0]);
        expect(fatal(dark.code == 0 && night && day)) << dark.said;
        expect(day->rgba[0] > 200 && night->rgba[0] < 60) << int{day->rgba[0]} << " " << int{night->rgba[0]};
    };

    "a window whose view is a script of its own is played as any other"_test = [] {
        const auto root = fresh("scripted");
        put(root / "app" / "hello.app.xdef.ts", R"(import { defineApp } from "omui/define";
export default defineApp({ name: "hello", version: "0.1.0", places: { windows: [{ id: "hello", view: "ui/main.ts", width: 300, height: 120 }] } });
)");
        put(root / "app" / "ui" / "main.ts", R"(import { mount, column, text } from "openmui";
mount("main", column({ width: "100%", height: "100%", background: "#ff0000" }, [text({ text: "Hello" })]));
)");
        const auto ran = plays(root, root / "app", root / "hello.png");
        expect(fatal(ran.code == 0)) << ran.said;
        const auto drawn = picture(os::fs::read(root / "hello.png").value_or(""));
        expect(fatal(drawn.has_value())) << ran.said;
        expect(drawn->width == 300 && drawn->height == 120);
        const auto corner = drawn->rgba.data() + (std::size_t{115} * 300 + 295) * 4;
        expect(corner[0] == 255 && corner[1] == 0 && corner[2] == 0) << "its own ground";
    };

    "one with no window of its own, and one that is none, each said"_test = [] {
        const auto root = fresh("none");
        put(root / "card" / "card.app.xdef.json", R"({"$format":"app@1","app":{"name":"card","version":"0.1.0","places":{"cards":[{"id":"c","view":"c.view.xdef.ts"}]}}})");
        const auto card = plays(root, root / "card", root / "card.png");
        expect(card.code == 2 && card.said.contains("no window of its own")) << card.said;
        put(root / "wrong" / "wrong.app.xdef.json", R"({"$format":"app@1","app":{"name":"wrong"}})");
        const auto wrong = plays(root, root / "wrong", root / "wrong.png");
        expect(wrong.code == 2 && wrong.said.contains("its version is missing")) << wrong.said;
    };
}};
