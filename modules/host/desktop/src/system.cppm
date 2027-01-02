// omui.host.desktop:system — the ports the frame loop stands on: a system that has windows, and what else a system does
// for a program. The loop knows neither by name. A provider is installed at each slot (mlibs.compose) before a host is
// made: omui.host.sdl3 for the windows, and for the services `install_system_services` (mpal, this package's feature
// `services`).
//
//     class Mine final : public omui::host::WindowSystem { … };
//     static const omui::host::WindowService service{.name = "mine", .system = +[]() -> omui::host::WindowSystem& { static Mine one; return one; }};
//     (void)mlibs::compose::process().install(omui::host::windows_slot, service, service.name);
//
// What a system has not, it leaves as it is here: each answer a base class gives says so ("not here"), and the loop goes
// on without it. The calls are a few in a frame, never one for a node or a pixel.
export module omui.host.desktop:system;

import std;
import mlibs.compose;
import mlibs.rhi;
import omui.agent;
import omui.core;
import omui.view;
import mrender.raster;
import mrender.vector;

export namespace omui::host {

class SystemWindow;

// How a window is opened.
struct Opening {
    std::string title;
    std::string app;  // the application's identity, where it has one ("org.example.notes"): what a desktop knows its windows by
    Size        size;
    std::optional<std::array<int, 2>> position;  // where it opens (none: where the system places it)
    bool        resizable = true;
    bool        vsync = true;
    std::string video_driver;   // the system's own names for how it shows and draws ("" its choice)
    std::string render_driver;
    bool        gpu = false;  // a device claims the window: no renderer of the system's
    // No system frame: the interface draws its own (D-75), over a window that shows what is behind where it draws nothing
    // (its shadow).
    bool        framework = false;
    // With `framework`: the window shows what is behind it, for corners and a shadow of the interface's own (Linux).
    // Without it the window is opaque and square.
    bool        see_through = false;
    // Made hidden, shown by `show` (UI Automation's adapter is attached to a window before it is first shown).
    bool        hidden = false;
    // The CPU's frames copied into the window's own framebuffer, with no renderer: no graphics library loaded for frames
    // the CPU already drew. Where the system keeps none, a renderer as asked. It shows a frame at once (no vsync): the
    // loop holds itself to the rate (held_to_refresh).
    bool        framebuffer = false;
    // Opened without the keyboard: what the person types goes on where it went.
    bool        quiet = false;
    // Never given the keyboard: a window under test, which takes nothing from the system's devices anyway.
    bool        focusable = true;
    // A child of this window (closes and minimises with it where the system has the notion), and modal: the parent takes
    // no input while it is open.
    SystemWindow* parent = nullptr;
    bool        modal = false;
};

// What came for a window since it was last asked.
struct Polled {
    std::vector<InputEvent>    events;
    bool                       quit = false;
    std::optional<WindowState> state;  // the system changed it
    std::optional<bool>        shown;  // whether any of it can be seen: hidden, minimized or covered, and back
    bool                       appearance = false;  // the system's light or dark appearance changed (`dark`)
    // Files let go over the window by a system that gives them, and not where they lie: told as a FileDropEvent.
    struct Dropped {
        Point                            position;
        std::vector<Runtime::ChosenFile> files;
    };
    std::vector<Dropped>       dropped;
};

// Web pages in the system's own view over a window (D-141: an external surface). Gone before the window.
class WebPages {
public:
    virtual ~WebPages() = default;
    // A page at `url`, told each change of it (from `poll`); 0: it could not be made.
    [[nodiscard]] virtual std::uint64_t open(std::string_view url, std::function<void(const WebPage&)> changed) = 0;
    // Where it is in the window (logical pixels, from the top left; the window `height` tall) and whether it shows.
    virtual void place(std::uint64_t page, Rect bounds, bool shown, float height) = 0;
    // "navigate" (an address), "back", "forward", "reload".
    [[nodiscard]] virtual bool command(std::uint64_t page, std::string_view what, std::string_view argument) = 0;
    virtual void close(std::uint64_t page) = 0;
    // Each page as it is now, told where it changed (each turn of the loop).
    virtual void poll() = 0;
};

// One window, as its system has it. It is closed with this object.
class SystemWindow {
public:
    SystemWindow() = default;
    SystemWindow(const SystemWindow&) = delete;
    SystemWindow& operator=(const SystemWindow&) = delete;
    virtual ~SystemWindow() = default;

    // ── how it is ──
    [[nodiscard]] virtual WindowState state() = 0;
    [[nodiscard]] virtual Size logical_size() = 0;
    [[nodiscard]] virtual float pixel_scale() = 0;
    // The refresh rate of the display it is on (Hz; 0 when it says none).
    [[nodiscard]] virtual double refresh_hz() { return 0; }
    [[nodiscard]] virtual bool has_keyboard_focus() = 0;
    // Its place on the screen in logical units: its frame (the system's decorations included) and its content — where
    // assistive technology says a node is; none where the system tells no place.
    [[nodiscard]] virtual std::optional<std::pair<Rect, Rect>> screen_bounds() { return std::nullopt; }
    // Whether what the interface leaves transparent shows what is behind.
    [[nodiscard]] virtual bool transparent() { return false; }
    // Whether the system holds it at a side or a quarter of the screen.
    [[nodiscard]] virtual bool tiled() { return false; }

    // ── what is asked of it ──
    virtual void show() = 0;
    virtual void minimize() = 0;
    virtual void toggle_maximize() = 0;
    virtual void set_fullscreen(bool on) = 0;
    // With the system's frame, or without it (the interface's own).
    virtual void set_framed(bool framed) = 0;
    // The system's menu of the window at a point (logical pixels); false where it has none.
    virtual bool menu(Point) { return false; }
    // Where the frame the interface draws begins, logical pixels in from the window's edge (its shadow's reach).
    virtual void shadow_reach(float) {}
    // Where the interface draws its maximize button, logical pixels (empty: none): Windows answers that point as its button.
    virtual void maximize_button(Rect) {}
    // What lies under a point (logical pixels), for the system's moving and resizing of a frameless window; none: the
    // system's own. False when the system cannot ask.
    virtual bool set_hit_test(std::function<WindowArea(Point)>) { return false; }
    // The same for a system that does not ask: every part of the window that is its to act on, told after a frame. False
    // where the system takes none.
    virtual bool set_parts(std::span<const WindowPart>) { return false; }
    // Input goes to what lies beneath the window (or back to it); false when the system cannot.
    virtual bool pass_through(bool) { return false; }
    // What the system shows of the window where no frame has reached yet, as when it has just been made larger.
    virtual void set_ground(Color) {}
    // The frame of the size the system last spoke of has been shown: it may show the window at that size.
    virtual void answer_resize() {}
    // Text is wanted, the caret there; none: no more.
    virtual void text_input(std::optional<Rect> caret) = 0;
    virtual void cursor(std::string_view shape) = 0;
    // The system's file chooser over the window; `chosen` is called once, on any thread (none: cancelled, or it could not
    // be shown). False: no chooser here.
    virtual bool choose_files(const Runtime::FileChoice&, Runtime::FilesChosen) { return false; }

    // ── its frames ──
    // Whether a present waits for the display's refresh, as a renderer's and a device's do when vsync is asked: a window's
    // own framebuffer shows a frame at once, and the loop holds itself to the rate.
    [[nodiscard]] virtual bool held_to_refresh() = 0;
    // Whether the frame given last is still on its way to the person's eyes: another would wait behind it, or be seen by
    // nobody. The loop draws the next once that one was seen (its poll wakes then), so that a frame shows what there is when
    // it can be shown. A system that takes one at any time says no.
    [[nodiscard]] virtual bool busy() { return false; }
    // Whether nothing of the window is seen before it has a frame. Then none stands in for the first one (a ground, where an
    // application has not drawn yet), which would wait until that was seen.
    [[nodiscard]] virtual bool seen_by_its_first_frame() { return false; }
    // The frame shown. `rows`: only those bands changed since the frame shown last; none: the whole frame.
    virtual void present(const mrender::raster::Surface& frame, std::optional<std::span<const mrender::RowSpan>> rows = std::nullopt) = 0;
    // The memory the next frame of this size is seen from, for a window that has one: the frame is drawn there, so nothing is
    // copied and the frame is kept once. `rows` are to be drawn, blue first (mrender::FrameOptions::blue_first); the others hold
    // what was shown last, those of `moved` where they are taken (mrender::DamageTracker::moved), or none does (`whole`) and every
    // row is to be drawn. Then it is `present_drawn`. None: no frame can be drawn there now, and one drawn elsewhere is given to
    // `present`.
    struct Canvas {
        mrender::raster::Surface pixels;  // over that memory
        bool                     whole = false;
    };
    [[nodiscard]] virtual std::optional<Canvas> canvas([[maybe_unused]] int width, [[maybe_unused]] int height, [[maybe_unused]] std::span<const mrender::RowSpan> rows,
                                                       [[maybe_unused]] const mrender::Moved& moved = {}) { return std::nullopt; }
    virtual void present_drawn() {}
    // The frame the window already shows, sent into its own framebuffer one band of rows at a time, top to bottom: the
    // framebuffer is whole, as after `present`, once the band ending at the last row is sent.
    virtual void present_band(const mrender::raster::Surface& frame, mrender::RowSpan band) = 0;
    // The window's framebuffer let go, so that a device claims the window: what it shows stays until the device presents.
    virtual void release_framebuffer() {}
    // And back, once the device let the window go: the CPU's next frame is shown in it. False: this window keeps none.
    virtual bool take_framebuffer() { return false; }
    // What it shows, read back.
    [[nodiscard]] virtual std::expected<mrender::raster::Surface, std::string> read_back() = 0;

    // ── what others are given of it ──
    // What a device of the same system claims it by (GpuDeviceOptions::window; none: a device cannot).
    [[nodiscard]] virtual mlibs::rhi::Target device_target() { return {}; }
    // The system's own window (an HWND, an NSWindow; null elsewhere): what the accessibility adapter is attached to.
    [[nodiscard]] virtual void* native() { return nullptr; }
    [[nodiscard]] virtual std::unique_ptr<WebPages> web_pages() { return nullptr; }
    // The window is the picture of what the program says by `protocol`. Whoever may read that is brought by a system that
    // has readers — a screen's reader, a desktop's agent — each with a conversation of its own, by the thread that polls.
    // False: this one brings nobody.
    using Readers = std::function<void(agent::Caller caller, std::unique_ptr<agent::Wire> wire)>;
    virtual bool read_by(std::string_view protocol, Readers) { return false; }

    // Events as the system would deliver them: through its queue and the translation a person's go through.
    virtual void synthesize(std::span<const InputEvent> events) = 0;
};

// How the system's windows are, whatever window it is.
struct WindowHabits {
    Platform platform = Platform::freedesktop;  // whose conventions the keys and the menus follow
    bool     controls_at_start = false;         // a window's buttons before its title (macOS)
    bool     edge = false;  // an edge, corners and a shadow of the system's own around a window the interface frames
};

// A system that has windows. One for the process.
class WindowSystem {
public:
    virtual ~WindowSystem() = default;
    [[nodiscard]] virtual WindowHabits habits() const noexcept { return {}; }

    // A host is made, and a window of it opens soon: what of the start needs nothing of this program --- another program that
    // has the windows --- may begin, and goes on beside what this one prepares. Nothing is waited for.
    virtual void begin() {}
    // Brought up as a window's opening does, before any window: a device can then be made on a thread of its own while the
    // window and the first frame are prepared. Idempotent; `open` calls it.
    virtual std::expected<void, std::string> start(std::string_view video_driver) = 0;
    // A host that brought it up for a device being made off this thread holds it until it lets go: while one holds it,
    // neither another host's `stop` nor the last window closing ends it under that device's making.
    virtual void hold() {}
    virtual void release() {}  // its hold given back, then `stop`
    // Let go when `start` brought it up, no window is open and no host holds it; else nothing.
    virtual void stop() {}

    virtual std::expected<std::unique_ptr<SystemWindow>, std::string> open(const Opening& opening) = 0;
    // Whether a window keeps a framebuffer of its own: the CPU's frames shown there need no renderer, so a device can
    // claim the window later (UI9).
    [[nodiscard]] virtual bool own_framebuffer() { return false; }
    // Whether a device can claim its windows: where none can, the CPU's frames are what they show.
    [[nodiscard]] virtual bool takes_device() const noexcept { return false; }
    // Whether a device can claim a see-through window.
    [[nodiscard]] virtual bool claims_see_through() { return false; }

    // The pending events of the windows, each for the window it is for, one `Polled` for each, in order. With `wait`,
    // sleeps up to `timeout` (none: until an event) for the first one.
    virtual std::vector<Polled> poll(std::span<SystemWindow* const> windows, bool wait, std::optional<std::chrono::milliseconds> timeout) = 0;
    // Whether events wait to be polled: asked between slices of work that is given up for them.
    [[nodiscard]] virtual bool input_waiting() = 0;
    // Wakes a poll that sleeps (from any thread).
    virtual void wake() = 0;

    // What was copied, given to `take` at once, or by a later `poll` where another program is asked for it (none: nothing).
    virtual void read_clipboard(std::function<void(std::string)> take) = 0;
    virtual void set_clipboard(std::string_view text) = 0;
    // The pointer kept to the focused window and reporting only its movement, or let go; whether the system did.
    virtual bool lock_pointer(bool) { return false; }
    // Gamepads started, once: only when the application takes their input (Runtime::gamepads_wanted).
    virtual void start_gamepads() {}
    // The system's handler of an address (the browser, the mail program).
    virtual bool open_url(std::string_view) { return false; }
    // A file given to the person: in their folder of downloads, a number added to its name when one is there already.
    virtual bool save_download(std::string_view, std::string_view) { return false; }
    // A tray icon with a menu, replacing the one before (none: removed); choosing an entry calls `chosen` with its verb.
    virtual bool tray(const std::vector<Runtime::MenuEntry>&, std::string_view, std::function<void(std::string_view verb)>) { return false; }
    // Whether the person prefers a dark appearance, where the system says it with its windows; none: it says nothing.
    [[nodiscard]] virtual std::optional<bool> dark() { return std::nullopt; }
    // The person's languages as the system states them, best first, as BCP 47 tags.
    [[nodiscard]] virtual std::vector<std::string> preferred_locales() { return {}; }
};

// The provider at `windows_slot`: made when it is first asked for.
struct WindowService {
    std::string_view name;
    WindowSystem& (*system)() = nullptr;
};
inline constexpr mlibs::compose::Slot<WindowService> windows_slot{
    {.id = "omui.host.desktop.windows",
     .summary = "the system that has the windows, the input and the clipboard",
     .absent = "depend on omui.host.sdl3 and call omui::host::sdl3::install() before a host is made (omui.sdk does)"}};
// The one installed, or none.
[[nodiscard]] WindowSystem* window_system() noexcept;

// The person's appearance and motion as the system says them; none of either: not said.
struct Appearance {
    std::optional<bool> dark, reduce_motion;
};
// They are read off the first frame's path and listened to while this lives.
class AppearanceWatch {
public:
    virtual ~AppearanceWatch() = default;
    // The first reading, waited for at most `wait`; none when it has not come (taken later, when it does).
    [[nodiscard]] virtual std::optional<Appearance> first(std::chrono::milliseconds wait) = 0;
    // What the system said since it was last taken (none: nothing new).
    [[nodiscard]] virtual std::optional<Appearance> take() = 0;
};

// What a system does for a program beside windows: by a desktop's portal, by the system's libraries, by opendesk.
class SystemServices {
public:
    virtual ~SystemServices() = default;
    // Null: not listened to here. `wake` is called, from any thread, when there is something to take.
    [[nodiscard]] virtual std::unique_ptr<AppearanceWatch> appearance(std::function<void()>) { return nullptr; }
    // A notification of the system's; pressed, it calls `pressed` (from any thread). False: not shown.
    virtual bool notify(std::string_view, const Runtime::Notice&, std::function<void()>) { return false; }
    // Files chosen by the person, answered once, on any thread. False: not here, and the window's chooser is asked.
    virtual bool choose_files(const Runtime::FileChoice&, Runtime::FilesChosen) { return false; }
};
struct SystemService {
    std::string_view name;
    std::unique_ptr<SystemServices> (*open)() = nullptr;  // a host's own
};
inline constexpr mlibs::compose::Slot<SystemService> services_slot{
    {.id = "omui.host.desktop.services",
     .summary = "the system's notifications, its choice of files, and the person's appearance",
     .absent = "build omui.host.desktop with its feature `services` and call omui::host::install_system_services() (omui.sdk does)"}};
// By mpal: the operating system's own (the feature `services`; without it, calling this does not link).
void install_system_services();

}  // namespace omui::host
