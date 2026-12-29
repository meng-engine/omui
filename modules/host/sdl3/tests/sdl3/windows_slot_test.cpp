// omui.host.sdl3 held to the window system's slot (omui.host.desktop.cts) on SDL's offscreen driver: what a person does
// is an event in SDL's queue, what they see is the window read back. The driver arranges and resizes nothing, and has no
// other program: what needs that is unsupported here.
import std;
import mcpplibs.mtest;
import mlibs.compose;
import omui.core;
import omui.host.desktop;
import omui.host.desktop.cts;
import omui.host.sdl3;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

host::WindowSystem& offscreen() {
    host::sdl3::install();
    host::WindowSystem& system = *host::window_system();
    (void)system.start("offscreen");
    return system;
}

void does(host::SystemWindow& window, InputEvent event) { window.synthesize(std::span(&event, 1)); }

}  // namespace

static UTest cases{"host.sdl3.slot", [] {
    static Point at{};
    static int   presses = 0;
    using host::SystemWindow;
    host::cts::Hands hands{
        .points = [](SystemWindow& w, Point p) { at = p, presses = 0, does(w, PointerEvent{.kind = PointerKind::move, .position = p}); },
        .presses = [](SystemWindow& w, MouseButton b, bool down) {
            presses += down;
            does(w, PointerEvent{.kind = down ? PointerKind::down : PointerKind::up, .position = at, .button = b, .clicks = static_cast<std::uint8_t>(std::max(presses, 1))});
        },
        .turns = [](SystemWindow& w, int down) { does(w, WheelEvent{.position = at, .delta = {0, 40.0f * static_cast<float>(down)}}); },
        .strikes = [](SystemWindow& w, Key k, Modifiers m, bool down) { does(w, KeyEvent{.kind = down ? KeyKind::down : KeyKind::up, .key = k, .mods = m}); },
        .writes = [](SystemWindow& w, std::string_view text) { does(w, TextEvent{std::string(text)}); },
        .closes = [](SystemWindow& w) { does(w, CloseRequestEvent{}); },
        .sees = [](SystemWindow& w) -> std::optional<mrender::raster::Surface> {
            auto seen = w.read_back();
            return seen ? std::optional(std::move(*seen)) : std::nullopt;
        }};
    host::cts::declare({.system = offscreen, .hands = std::move(hands), .arranges = false}, {.subject = "omui.host.sdl3", .required = {"points", "sees", "strikes"}});
}};
