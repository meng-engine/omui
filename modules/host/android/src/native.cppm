// omui.host.android:native — what the platform's NativeActivity gives the
// host, without one of its types: the window appearing, changing and going,
// the activity pausing, resuming and ending, the person's touches and keys,
// and the window's pixels. Defined in native/activity.cpp, built for Android
// alone, where the NDK's headers are.
module omui.host.android:native;

import std;

namespace omui::android::native {

struct Event {
    enum class Kind : std::uint8_t {
        window,       // a window to draw in (its size in display())
        no_window,    // gone: nothing is drawn until the next
        resized,
        paused,
        resumed,
        destroyed,    // the activity ends: the program returns
        touch_down,
        touch_up,
        touch_move,
        touch_cancel,
        key_down,
        key_up,
        focus,        // the window has the person's focus (pointer = 1) or not (0)
        started,      // the activity is seen again
        stopped,      // it is seen no longer: another application, or the home screen
        committed,    // an input method wrote `text`
        composing,    // … composes `text` (empty: nothing)
        network,      // the default network or its addresses changed
        overlay_tapped,   // the round over other applications was tapped,
        overlay_held,     // … held,
        overlay_card,     // … its card was touched at x, y (the card's pixels),
        overlay_outside,  // … or a touch went elsewhere
        overlay_carried,  // the round was taken along with a card open
    };
    Kind          kind = Kind::window;
    std::int32_t  pointer = 0;  // a touch's id; focus: whether it is gained
    float         x = 0, y = 0; // physical pixels from the window's top left
    std::int32_t  key = 0;      // the platform's key code
    std::uint32_t meta = 0;     // its meta state (shift, control, alt …)
    std::uint32_t written = 0;  // a key_down: the character the device's key map writes for it; 0: none
    std::string   text{};       // committed, composing
};

struct Display {
    int   width = 0, height = 0;  // the window, in physical pixels
    float density = 1;            // physical pixels per logical pixel (dpi / 160)
    // The part of it the system's bars and keyboard do not cover: where the application is drawn.
    int   left = 0, top = 0, inner_width = 0, inner_height = 0;
};

// Whether the platform's activity started this program (else it runs on its own: a test).
[[nodiscard]] bool started_by_activity();
// What happened since the last call, waiting up to `wait` for the first (negative: until something does).
[[nodiscard]] std::vector<Event> next(std::chrono::milliseconds wait);
// The window, as it is now.
[[nodiscard]] Display display();
// The frame (RGBA, premultiplied, rows `stride` bytes apart) onto the window at (left, top), what is around it in
// `around`; false while there is no window.
bool present(const std::uint8_t* pixels, int width, int height, std::size_t stride, int left, int top, std::array<std::uint8_t, 4> around);
// The soft keyboard, shown or put away. With the package's Java (omui/host) it writes into a view that takes what an
// input method composes; without, into the window, which hears its keys alone.
void keyboard(bool shown);
// Events of the network from now on (needs the package's Java).
void watch_network();
// Whether the person lets the application show over others, and the system's page where they do.
[[nodiscard]] bool may_overlay();
void allow_overlay();
// The round over other applications and the card beside it, given as pictures (RGBA, premultiplied, rows without a gap;
// `ring` 0xAARRGGBB). No pixels: the card closed.
// `card_width`, `card_height`: the card's window, which lies along the round's outer edges, its picture as large.
void overlay_round(const std::uint8_t* pixels, int width, int height, std::uint32_t ring, int card_width, int card_height);
void overlay_card(const std::uint8_t* pixels, int width, int height);
void overlay_gone();
// The application in front again.
void come_back();
// The system's bars' icons: dark upon a light ground, light upon a dark one.
void bars_upon(bool light_ground);
// Wakes next() from another thread (an agent's request, a task's result).
void wake();
// The application's own directory (the activity's internal data path).
[[nodiscard]] std::filesystem::path files_directory();
// Where its native libraries were unpacked, its APK, and the name servers of the network it is on (from any thread).
struct Carried {
    std::string              libraries, package;
    std::vector<std::string> name_servers;
};
[[nodiscard]] Carried carried();
// The files of the APK's `assets/<directory>` in the application's own directory (copied
// where missing or of another size): what the program reads by path (the default fonts).
[[nodiscard]] std::filesystem::path unpack_assets(std::string_view directory);
// The person left (Back with nothing to close): the task goes behind, and the program goes on.
void leave();
// A line in the system's log (logcat), under the application's tag.
void log(std::string_view text);

}  // namespace omui::android::native
