// omui.host.sdl3:system — SDL as omui.host.desktop's window system, as the units here share it: no SDL type crosses this
// line (SDL lives in native/sdl.cpp).
module omui.host.sdl3:system;

import std;
import omui.core;
import omui.view;
import omui.host.desktop;

namespace omui::host::sdl3 {

class SdlSystem final : public WindowSystem {
public:
    WindowHabits habits() const noexcept override;
    std::expected<void, std::string> start(std::string_view video_driver) override;
    void hold() override;
    void release() override;
    void stop() override;
    std::expected<std::unique_ptr<SystemWindow>, std::string> open(const Opening& opening) override;
    // X11's, Windows' and the offscreen driver's windows keep one.
    bool own_framebuffer() override;
    bool takes_device() const noexcept override { return true; }
    // X11, where the window is see-through by its visual alone (SDL_GPU refuses the windows SDL itself made transparent).
    bool claims_see_through() override;
    // An event goes to the window it names (the pointer's, the keyboard focus's); what names none — the appearance, a
    // gamepad — to the window with the focus, else the first; the program's quit to all.
    std::vector<Polled> poll(std::span<SystemWindow* const> windows, bool wait, std::optional<std::chrono::milliseconds> timeout) override;
    bool input_waiting() override;
    void wake() override;
    void read_clipboard(std::function<void(std::string)> take) override;
    void set_clipboard(std::string_view text) override;
    bool lock_pointer(bool held) override;
    // SDL's subsystem, hot-plugged through its mapping database: it watches for devices, and where the system gives it no
    // notice of them (no /dev/input) it wakes the loop every three seconds to look.
    void start_gamepads() override;
    bool open_url(std::string_view url) override;
    bool save_download(std::string_view name, std::string_view bytes) override;
    bool tray(const std::vector<Runtime::MenuEntry>& entries, std::string_view tooltip, std::function<void(std::string_view verb)> chosen) override;
    // Windows and macOS (this build's Linux: SDL has no D-Bus here, and the desktop's portal is a service's to read).
    std::optional<bool> dark() override;
    std::vector<std::string> preferred_locales() override;
};
[[nodiscard]] SdlSystem& sdl();

// Web pages in the system's own web view, in a window of the system's (an NSWindow); null: it has none. Declared on every
// system, defined where one has it (macOS: WKWebView, through mcpplibs.os's Objective-C runtime; src/macos, built for it
// alone) and called only in a branch `if constexpr` keeps for that system.
[[nodiscard]] std::unique_ptr<WebPages> open_web_pages(void* system_window);

// What SDL does not say to a system (native/system_frame.cpp), by the handles SDL gives.
namespace system {
struct X11 {
    void*         display = nullptr;
    unsigned long window = 0;
};
void frame_extents(const X11& w, std::uint32_t reach);
[[nodiscard]] bool tiled(const X11& w);
[[nodiscard]] bool composited(const X11& w);
// A visual with an alpha channel (32 bits, true colour) of the default screen; none where the server has none.
[[nodiscard]] std::optional<unsigned long> alpha_visual();
// The move the window manager was asked for by the press just heard is called off (EWMH's _NET_WM_MOVERESIZE_CANCEL).
void cancel_move(const X11& w);
void maximize_button(void* hwnd, std::array<int, 4> at);  // left, top, right, bottom, client pixels; all 0: none
void keep_shadow(void* hwnd);
[[nodiscard]] bool arranged(void* hwnd);
void cocoa_frame(void* window, bool framework);
// X11's resize handshake (_NET_WM_SYNC_REQUEST): before the window manager changes the window's size it says a number,
// and it shows the window at that size once the window has set its counter to it (TB8).
// A window's title said to the window manager in UTF-8. SDL gives it none where the X library finds no data for the
// process's locale (a libX11 of its own tree): the desktop then lists the window without a name.
void name_window(const X11& w, std::string_view title);
[[nodiscard]] std::uint64_t resize_counter(const X11& w);  // made and declared to the manager; 0: none to be had
void resize_answer(const X11& w, std::uint64_t counter, std::int64_t value);
void resize_forget(const X11& w, std::uint64_t counter);
struct ResizeNews {
    std::optional<std::int64_t> asked;              // the manager's number for a size to come
    bool                        configured = false;  // the window's size (or place) changed
};
[[nodiscard]] ResizeNews resize_news(const X11& w, const void* event);  // what an X event says of this window
// A press of the first button in this window as an X event tells it: when the server heard it (its milliseconds, the
// same in every event that tells the press) and where, in the window's pixels.
struct Press {
    unsigned long at = 0;
    double        x = 0, y = 0;
};
[[nodiscard]] std::optional<Press> press_news(const X11& w, const void* event);
// What the server shows where no frame has reached (0xAARRGGBB), the picture there is kept at the top left.
void ground(const X11& w, std::uint32_t argb);
}  // namespace system

}  // namespace omui::host::sdl3
