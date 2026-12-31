// omui.host.android — omui on Android (W10, G1): the framework draws every
// pixel (D-140) into the window the platform's NativeActivity gives it; what an input method composes is written
// where text is; the
// person's touches are pointers (touch: Android's conventions — a stretch at
// a scroll's edge is not Android's, a touch held asks for the context menu),
// Back is Escape (what is open closes; when nothing changes, the activity ends);
// the activity pausing stops the frames, resuming starts them.
//
//     int main() {                        // the application's library (kind = "app")
//         omui::AndroidHost phone({.app = "org.example.notes"});
//         phone.mount("main", notes());
//         return phone.run();             // until the activity ends
//     }
export module omui.host.android;

import std;
import omui.core;
import omui.view;
import mlibs.text;

export namespace omui {

// What the platform says of the application and its phone, for what a program does itself: running the programs it
// carries, telling a program it starts where the network's names are.
struct AndroidApplication {
    std::filesystem::path    files;         // its own directory
    std::filesystem::path    libraries;     // where its native libraries were unpacked: Android starts files from there alone
    std::filesystem::path    package;       // its APK
    std::vector<std::string> name_servers;  // of the network it is on (empty: none, or no ACCESS_NETWORK_STATE)
};
// Empty where the platform's activity did not start the program.
[[nodiscard]] AndroidApplication android_application();

// A card over other applications, as the program mounted it in its window's runtime: whether it is still open, and
// putting it away. The window goes once it is put away and what moves in it has come to rest.
struct AndroidCard {
    std::function<bool()> open;
    std::function<void()> put_away;
};

// A round over other applications, shown while the activity is not seen and where the person allows it; a tap brings the
// application back, a press held opens the card. The card has a window of its own about the round, drawn a frame at a
// time as the program's interface is, so what moves in it moves as it would in the application's window. The
// application's manifest declares `android.permission.SYSTEM_ALERT_WINDOW`; without it, it cannot be allowed.
struct AndroidOverlay {
    float                    size = 56;  // the round's, in logical pixels
    std::function<Element()> face;       // what it shows, over nothing
    // Mounted in `runtime` as the slot "overlay", the round's top left being at `round` in it; none: a hold does nothing.
    std::function<AndroidCard(Runtime& runtime, Point round)> card;
    Size                                                      card_room = {320, 240};  // the card's window, the round in it
    Theme                                                     theme = Theme::light();
};
// From the program's thread. None: taken away. Set again (another theme, another picture), it is drawn anew.
void android_overlay(std::optional<AndroidOverlay> wanted);
[[nodiscard]] bool android_may_overlay();  // the person has allowed it
void android_allow_overlay();              // opens the system's page where the person does
// The name servers anew, each time the network changes (called on the program's thread).
void android_on_network(std::function<void(std::vector<std::string>)> changed);

struct AndroidOptions {
    std::string                 app = "app";         // the application's name (logs)
    Theme                       theme = Theme::light();
    mlibs::text::FontCollection* fonts = nullptr;    // none: the defaults
    Color                       background = Color::white();
    bool                        reduce_motion = false;
};

class AndroidHost {
public:
    explicit AndroidHost(AndroidOptions options = {});
    ~AndroidHost();
    AndroidHost(const AndroidHost&) = delete;
    AndroidHost& operator=(const AndroidHost&) = delete;

    [[nodiscard]] Runtime& runtime() noexcept;
    NodeId mount(std::string_view slot, View view);
    // Whether the platform's activity started this program (else there is no window to draw in).
    [[nodiscard]] static bool in_activity();
    // Frames while the activity lives: the window's, the person's input; returns when it ends (0).
    int run();
    // Frames shown so far (a test's, a log's).
    [[nodiscard]] std::size_t frames_shown() const noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace omui
