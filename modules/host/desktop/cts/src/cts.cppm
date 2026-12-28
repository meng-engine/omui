// omui.host.desktop.cts — what a window system does for the frame loop, as cases (mlibs.cts), each against a provider
// of the slot `omui.host.desktop.windows`. The loop is the same upon every system because these hold on each:
//
//     window.open      a window has a size and a scale, and shows nothing it was not given
//     window.apart     what happens to one window is told of that one
//     window.size      a person makes it another size: the window says so, and its new size is the one it says
//     window.state     it fills the screen's room and goes back, and says which it is
//     window.closes    a person who closes it asks; it is gone when the application lets it go
//     frame.whole      a frame is what a person sees, pixel for pixel
//     frame.rows       of a frame that names its changed rows, those are taken
//     frame.last       of frames shown one upon another the last is what stays
//     input.pointer    a press has its place, its button and how often it came
//     input.wheel      a notch down is so many pixels of content
//     input.keys       a key is what is printed on it, with what is held beside it
//     input.text       text comes where it is wanted, and only then
//     clipboard.own    what the application copied is there again
//     clipboard.others what another program copied is given, and what this one did is given to it
//     loop.wakes       a loop that sleeps is woken from another thread, and by its own time
//
// A provider's tests give a probe: its system, and a person's hands upon it. What the hands cannot do is left empty, and
// what needs it is unsupported, never passed.
//
//     namespace windows = omui::host::cts;
//     windows::declare({.system = …, .hands = {.points = …}}, {.subject = "omui.host.sdl3"});
export module omui.host.desktop.cts;

import std;
export import mlibs.cts;
export import omui.host.desktop;
import omui.core;
import mrender.raster;

export namespace omui::host::cts {

inline constexpr std::string_view contract = "omui.host.desktop.windows@1";

// A person, and what lies beyond the program. Places are logical pixels of the window; keys are said by what is on them.
struct Hands {
    std::function<void(SystemWindow&, Point)>                        points;
    std::function<void(SystemWindow&, MouseButton, bool down)>       presses;
    std::function<void(SystemWindow&, int notches_down)>             turns;
    std::function<void(SystemWindow&, Key, Modifiers, bool down)>    strikes;
    std::function<void(SystemWindow&, std::string_view text)>        writes;    // as an input method commits it
    std::function<void(SystemWindow&, Size)>                         resizes;
    std::function<void(SystemWindow&)>                               closes;
    std::function<void(std::string_view)>                            copies;    // in another program
    std::function<std::string()>                                     pastes;    // there
    // What is on the screen where the window is; none: not yet.
    std::function<std::optional<mrender::raster::Surface>(SystemWindow&)> sees;
};

struct Probe {
    std::function<WindowSystem&()> system;
    Hands                          hands;
    bool                           arranges = true;  // its windows can fill the screen and go back
    // A window has been opened: where the hands know windows by another name than this object, which one it is.
    std::function<void(SystemWindow&)> opened;
    // Between turns, where the other side has to be given time or run by hand.
    std::function<void()>          rests;
};

// Every case against the probe's system: mtest's conformance cases `<subject>/<case>`.
void declare(const Probe& probe, mlibs::cts::Against who, std::source_location at = std::source_location::current());

}  // namespace omui::host::cts
