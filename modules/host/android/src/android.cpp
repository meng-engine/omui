// omui on Android (omui.host.android): the loop — what the activity hands
// over becomes the runtime's input and size, each frame drawn on the CPU and
// shown in the window.
module omui.host.android;

import std;
import omui.core;
import omui.view;
import mrender.raster;
import mrender.vector;
import mrender.frame;
import mrender.text;
import mlibs.text;
import mlibs.utf8;
import :native;

namespace omui {

namespace native = android::native;

namespace {

// Android's key codes the interface reads (android/keycodes.h).
std::optional<Key> key_of(std::int32_t code) {
    if (code >= 29 && code <= 54) return static_cast<Key>(static_cast<int>(Key::a) + (code - 29));          // A … Z
    if (code >= 7 && code <= 16) return static_cast<Key>(static_cast<int>(Key::digit0) + (code - 7));       // 0 … 9
    switch (code) {
        case 4: return Key::escape;       // Back
        case 111: return Key::escape;
        case 66: return Key::enter;
        case 67: return Key::backspace;   // DEL is Backspace
        case 112: return Key::delete_;    // FORWARD_DEL
        case 61: return Key::tab;
        case 62: return Key::space;
        case 19: return Key::up;
        case 20: return Key::down;
        case 21: return Key::left;
        case 22: return Key::right;
        case 122: return Key::home;
        case 123: return Key::end;
        case 92: return Key::page_up;
        case 93: return Key::page_down;
        case 82: return Key::menu;
        default: return std::nullopt;
    }
}

Modifiers modifiers_of(std::uint32_t meta) {
    Modifiers out;
    if (meta & 0x1) out = out | Modifier::shift;    // META_SHIFT_ON
    if (meta & 0x2) out = out | Modifier::alt;      // META_ALT_ON
    if (meta & 0x1000) out = out | Modifier::ctrl;  // META_CTRL_ON
    if (meta & 0x10000) out = out | Modifier::meta; // META_META_ON
    return out;
}


// What the application asked of the platform, kept for the host's loop.
std::optional<AndroidOverlay>                       wanted_overlay;
bool                                                overlay_changed = false;
std::function<void(std::vector<std::string>)>       network_heard;
bool                                                network_watched = false;

// A small surface of its own: an interface drawn on the CPU over nothing, for a window over other applications.
struct Surfaced {
    std::unique_ptr<Runtime> runtime;
    mrender::CpuFrame        composed;
    mrender::DamageTracker   damage;  // the rows the next list changes
    AndroidCard              held;  // the card mounted in it (before the runtime goes, so destroyed first)
    mrender::raster::Surface frame;
    std::vector<std::uint8_t> pixels;  // rows without a gap
    int                      width = 0, height = 0;
    bool                     moving = false;  // another frame is wanted soon

    // Its pixels as it is now, in logical pixels `size` at `scale`.
    void draw(mrender::text::GlyphCache& glyphs) {
        const FrameOutput out = runtime->frame(FrameInput{});
        moving = out.animating || out.next_timer.has_value();
        const float scale = runtime->scale();
        width = static_cast<int>(std::lround(runtime->size().width * scale));
        height = static_cast<int>(std::lround(runtime->size().height * scale));
        if (width <= 0 || height <= 0) return;
        if (frame.width() != width || frame.height() != height) frame = mrender::raster::Surface(width, height), damage = {};
        const mrender::DisplayList& list = runtime->display_list();
        const mrender::Resources resources{&runtime->images(), &glyphs};
        const mrender::FrameLayer layer{.name = "ui", .list = &list, .resources = resources, .scale = scale};
        mrender::FrameOptions how;
        how.background = Color::transparent();
        how.rows = damage.update(list, width, height, scale, resources, true), how.moved = damage.moved();
        how.parallel = &raster_parallel();
        if (!how.rows.empty()) (void)composed.render({&layer, 1}, frame, how);
        pixels.resize(static_cast<std::size_t>(width) * height * 4);
        for (int row = 0; row < height; ++row)
            std::memcpy(pixels.data() + static_cast<std::size_t>(row) * width * 4, frame.row(row), static_cast<std::size_t>(width) * 4);
    }
};

std::uint32_t argb(Color colour) {
    const auto part = [](float value) { return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return part(colour.a) << 24 | part(colour.r) << 16 | part(colour.g) << 8 | part(colour.b);
}

// How long until the next frame of what moves is due, the last one begun at `begun`.
std::chrono::milliseconds until_next(std::chrono::steady_clock::time_point begun) {
    const auto left = std::chrono::milliseconds(16) - std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begun);
    return std::max(left, std::chrono::milliseconds(0));
}

}  // namespace

void android_overlay(std::optional<AndroidOverlay> wanted) {
    wanted_overlay = std::move(wanted);
    overlay_changed = true;
    if (native::started_by_activity()) native::wake();
}
bool android_may_overlay() { return native::started_by_activity() && native::may_overlay(); }
void android_allow_overlay() {
    if (native::started_by_activity()) native::allow_overlay();
}
void android_on_network(std::function<void(std::vector<std::string>)> changed) {
    network_heard = std::move(changed);
    if (native::started_by_activity()) native::wake();
}

// Whether `at` is on what is being written — the focused text input or within it. What lies over it is not.
bool writes_at(const Runtime& runtime, Point at) {
    if (!runtime.text_input_rect()) return false;
    const NodeId writing = runtime.focused();
    for (NodeId node = runtime.hit_test(at); node; node = runtime.parent(node))
        if (node == writing) return true;
    return false;
}

constexpr float                     kTapSlop = 8;    // how far a tap's finger may move
constexpr std::chrono::milliseconds kTapTime{500};  // and how long it may stay

struct AndroidHost::Impl {
    AndroidOptions                               options;
    std::unique_ptr<mlibs::text::FontCollection> own_fonts;
    std::unique_ptr<Runtime>                     runtime;
    std::unique_ptr<mrender::text::GlyphCache>   glyphs;
    mrender::CpuFrame                            composed;  // the frame's entry (mrender.frame)
    mrender::raster::Surface                     frame;
    mrender::DamageTracker                       damage;  // the rows the next list changes
    std::uint64_t                                shown = 0;
    std::size_t                                  frames_shown = 0;
    bool                                         has_window = false, resumed = true;
    int                                          left = 0, top = 0;           // where the application is drawn in the window
    bool                                         typing = false;              // the soft keyboard is asked for
    // A finger down that may yet be a tap: it has not gone anywhere, and not for long.
    struct Tapping {
        std::uint32_t                         pointer;
        Point                                 at;
        std::chrono::steady_clock::time_point since;
    };
    std::optional<Tapping> tapping;
    std::optional<bool>                          light_ground;                // what the system's bars stand upon
    bool                                         seen = true;                 // the activity is started
    mlibs::text::FontCollection*                 written_with = nullptr;
    std::unique_ptr<Surfaced>                    round, card;                 // over other applications, while not seen

    std::unique_ptr<Surfaced> surfaced(const AndroidOverlay& overlay, Size size, bool still) const {
        auto out = std::make_unique<Surfaced>();
        RuntimeOptions how;
        how.theme = overlay.theme;
        how.fonts = written_with;
        how.clock = hanim::Clock::interactive();
        how.reduce_motion = still;  // the round is drawn when something is done to it; the card a frame at a time
        out->runtime = std::make_unique<Runtime>(how);
        out->runtime->resize(size, runtime->scale());
        return out;
    }

    void draws_round() {
        const AndroidOverlay& overlay = *wanted_overlay;
        const float margin = overlay.size / 6;  // room for it to swell in under a finger, and for the ring a hold fills
        round = surfaced(overlay, {overlay.size + 2 * margin, overlay.size + 2 * margin}, true);
        (void)round->runtime->mount("overlay", stack({.id = "round", .padding = Edges(margin)}, {overlay.face()}));
        round->draw(*glyphs);
        const float scale = runtime->scale();
        native::overlay_round(round->pixels.data(), round->width, round->height, argb(overlay.theme.color("accent")),
                              static_cast<int>(std::lround(overlay.card_room.width * scale)),
                              static_cast<int>(std::lround(overlay.card_room.height * scale)));
    }

    // The card's window about the round: at the side and the half of the screen the round is at, along its own window's
    // outer edges, so the round is in the card's picture where it is on the screen.
    void opens_card(bool at_right, bool low) {
        const AndroidOverlay& overlay = *wanted_overlay;
        const float margin = overlay.size / 6;
        const Point at{at_right ? overlay.card_room.width - margin - overlay.size : margin,
                       low ? overlay.card_room.height - margin - overlay.size : margin};
        card = surfaced(overlay, overlay.card_room, false);
        card->held = overlay.card(*card->runtime, at);
        draws_card();
    }

    void draws_card() {
        if (!card) return;
        card->draw(*glyphs);
        native::overlay_card(card->pixels.data(), card->width, card->height);
        // Put away, and at rest: its window goes and the round is seen again.
        if (!card->moving && card->held.open && !card->held.open()) closes_card();
    }

    // Put away in a frame of the card's own: the runtime's clock stands at its last frame, seconds ago while it rested,
    // and what is changed outside a frame would be taken to have moved all the way already.
    void puts_away() {
        if (!card || !card->held.put_away) return;
        card->runtime->queue().post(card->held.put_away);
        draws_card();
    }

    void closes_card() {
        if (!card) return;
        native::overlay_card(nullptr, 0, 0);
        card.reset();
    }

    // Shown while the activity is not seen, where it is wanted and allowed; gone else.
    void overlays() {
        if (!seen && wanted_overlay && wanted_overlay->face && native::may_overlay()) return draws_round();
        if (!round) return;
        native::overlay_gone();
        round.reset();
        card.reset();
    }

    // The card touched at a point of its pixels: a press there, as a finger's.
    void presses_card(float x, float y) {
        if (!card) return;
        const float scale = card->runtime->scale();
        PointerEvent press;
        press.kind = PointerKind::down;
        press.position = {x / scale, y / scale};
        press.type = PointerType::touch;
        press.button = MouseButton::left;
        press.buttons = 1;
        FrameInput down;
        down.events.emplace_back(press);
        (void)card->runtime->frame(down);
        press.kind = PointerKind::up;
        press.buttons = 0;
        FrameInput up;
        up.events.emplace_back(press);
        (void)card->runtime->frame(up);
    }

    void fit() {
        // The window in logical pixels: the display's density is the scale.
        const native::Display d = native::display();
        if (d.width <= 0 || d.height <= 0) return;
        const float scale = d.density > 0 ? d.density : 1.0f;
        left = d.left, top = d.top;
        runtime->resize({static_cast<float>(d.inner_width) / scale, static_cast<float>(d.inner_height) / scale}, scale);
    }

    void show() {
        const mrender::DisplayList& list = runtime->display_list();
        const float scale = runtime->scale();
        const int width = static_cast<int>(std::lround(runtime->size().width * scale));
        const int height = static_cast<int>(std::lround(runtime->size().height * scale));
        if (width <= 0 || height <= 0) return;
        const std::uint64_t key = mrender::frame_key(list, runtime->images());  // an image changed in place draws anew
        if (key == shown && frame.width() == width && frame.height() == height) return;
        if (frame.width() != width || frame.height() != height) frame = mrender::raster::Surface(width, height), damage = {};
        const mrender::Resources resources{&runtime->images(), glyphs.get()};
        const mrender::FrameLayer ui_layer{.name = "ui", .list = &list, .resources = resources, .scale = scale};
        mrender::FrameOptions how;
        how.background = options.background;
        how.external = [this](std::uint64_t number) { return runtime->picture(number); };  // a world in a viewport
        // Only the rows the list changes, their bands drawn at the same time: the bytes of a whole render.
        how.rows = damage.update(list, width, height, scale, resources, true), how.moved = damage.moved();
        how.parallel = &raster_parallel();
        if (!how.rows.empty()) (void)composed.render({&ui_layer, 1}, frame, how);
        const auto* first = reinterpret_cast<const std::uint8_t*>(frame.row(0));
        const std::size_t stride = height > 1 ? static_cast<std::size_t>(reinterpret_cast<const std::uint8_t*>(frame.row(1)) - first)
                                              : static_cast<std::size_t>(width) * 4;
        // The bars stand upon the application's own ground, as its first pixel is.
        std::array<std::uint8_t, 4> around{};
        std::memcpy(around.data(), first, around.size());
        if (const bool light = around[0] * 3 + around[1] * 6 + around[2] > 1280; light_ground != light) {
            light_ground = light;
            native::bars_upon(light);
        }
        if (native::present(first, width, height, stride, left, top, around)) {
            shown = key;
            ++frames_shown;
        }
    }
};

AndroidHost::AndroidHost(AndroidOptions options) : impl_(std::make_unique<Impl>()) {
    Impl& d = *impl_;
    d.options = std::move(options);
    // The platform's conventions: Android's (the context menu by a touch held, no stretch at a scroll's edge).
    set_platform(Platform::android);
    mlibs::text::FontCollection* fonts = d.options.fonts;
    if (!fonts) {
        // The default fonts travel in the APK (assets/fonts, mlibs.text's deploy): unpacked once into the
        // application's own directory, read from there.
        d.own_fonts = std::make_unique<mlibs::text::FontCollection>();
        const std::filesystem::path unpacked = native::started_by_activity() ? native::unpack_assets("fonts") : std::filesystem::path();
        if (auto loaded = unpacked.empty() ? d.own_fonts->add_defaults() : d.own_fonts->add_defaults(unpacked); !loaded)
            native::log(std::format("{}: the default fonts: {}", d.options.app, loaded.error()));
        fonts = d.own_fonts.get();
    }
    d.glyphs = std::make_unique<mrender::text::GlyphCache>(*fonts);
    d.written_with = fonts;
    RuntimeOptions ro;
    ro.theme = d.options.theme;
    ro.fonts = fonts;
    ro.clock = hanim::Clock::interactive();
    ro.reduce_motion = d.options.reduce_motion;
    d.runtime = std::make_unique<Runtime>(ro);
    d.runtime->queue().on_post([] { native::wake(); });  // what another thread brings is taken now, not at the next touch
}

AndroidHost::~AndroidHost() = default;

Runtime& AndroidHost::runtime() noexcept { return *impl_->runtime; }
NodeId AndroidHost::mount(std::string_view slot, View view) { return impl_->runtime->mount(slot, std::move(view)); }
bool AndroidHost::in_activity() { return native::started_by_activity(); }

AndroidApplication android_application() {
    if (!native::started_by_activity()) return {};
    native::Carried carried = native::carried();
    return {native::files_directory(), carried.libraries, carried.package, std::move(carried.name_servers)};
}
std::size_t AndroidHost::frames_shown() const noexcept { return impl_->frames_shown; }

int AndroidHost::run() {
    Impl& d = *impl_;
    if (!native::started_by_activity()) {
        native::log(std::format("{}: no activity started this program: on Android an application is opened by the platform (mcpp run --pkg-format apk)",
                                d.options.app));
        return 1;
    }
    native::log(std::format("{}: running", d.options.app));
    std::optional<seconds> next_timer;
    bool animating = true;  // the first frame
    auto drawn = std::chrono::steady_clock::now();  // when the last frame was begun
    for (;;) {
        // Frames while something moves; else asleep until something happens, or the next timer.
        std::chrono::milliseconds wait{-1};
        if (d.has_window && d.resumed) {
            if (animating) wait = until_next(drawn);
            else if (next_timer) wait = std::chrono::milliseconds(std::max<std::int64_t>(0, static_cast<std::int64_t>((*next_timer - d.runtime->now()).count() * 1000)));
        }
        if (d.card && d.card->moving) wait = until_next(drawn);
        FrameInput in;
        bool ended = false;
        bool back = false;  // Back pressed: what is open closes; with nothing open, the activity ends
        const std::vector<native::Event> happened = native::next(wait);
        drawn = std::chrono::steady_clock::now();
        for (const native::Event& e : happened) {
            const float scale = d.runtime->scale();
            const Point at{(e.x - static_cast<float>(d.left)) / scale, (e.y - static_cast<float>(d.top)) / scale};
            switch (e.kind) {
                case native::Event::Kind::window:
                    d.has_window = true;
                    d.shown = 0;
                    d.fit();
                    break;
                case native::Event::Kind::no_window: d.has_window = false; break;
                case native::Event::Kind::resized:
                    d.fit();
                    d.shown = 0;
                    break;
                case native::Event::Kind::paused:
                    // What is held will not be let go here: taken back.
                    in.events.emplace_back(FocusEvent{.gained = false});
                    d.resumed = false;
                    break;
                case native::Event::Kind::resumed:
                    d.resumed = true;
                    d.shown = 0;
                    break;
                case native::Event::Kind::destroyed: ended = true; break;
                case native::Event::Kind::started:
                    d.seen = true;
                    d.overlays();
                    break;
                case native::Event::Kind::stopped:
                    d.seen = false;
                    d.overlays();
                    break;
                case native::Event::Kind::committed: in.events.emplace_back(TextEvent{.text = e.text}); break;
                case native::Event::Kind::composing: {
                    const auto end = static_cast<std::int32_t>(e.text.size());
                    in.events.emplace_back(PreeditEvent{.text = e.text, .cursor_begin = end, .cursor_end = end});
                    break;
                }
                case native::Event::Kind::network:
                    if (network_heard) network_heard(native::carried().name_servers);
                    break;
                case native::Event::Kind::overlay_tapped:
                    // With a card open it puts it away; else (or as it goes) the application comes back.
                    if (d.card && d.card->held.open && d.card->held.open()) {
                        d.puts_away();
                    } else {
                        d.closes_card();
                        native::come_back();
                    }
                    break;
                case native::Event::Kind::overlay_held:
                    // Held again as a card goes: it is opened anew at once.
                    if (d.card && !(d.card->held.open && d.card->held.open())) d.closes_card();
                    if (wanted_overlay && wanted_overlay->card && !d.card) d.opens_card(e.x > 0, e.y > 0);
                    break;
                case native::Event::Kind::overlay_card:
                    d.presses_card(e.x, e.y);
                    d.draws_card();
                    break;
                case native::Event::Kind::overlay_carried: d.closes_card(); break;
                case native::Event::Kind::overlay_outside: d.puts_away(); break;
                case native::Event::Kind::focus: in.events.emplace_back(FocusEvent{.gained = e.pointer != 0}); break;
                case native::Event::Kind::touch_down:
                case native::Event::Kind::touch_up:
                case native::Event::Kind::touch_move:
                case native::Event::Kind::touch_cancel: {
                    PointerEvent p;
                    p.kind = e.kind == native::Event::Kind::touch_down ? PointerKind::down
                             : e.kind == native::Event::Kind::touch_up ? PointerKind::up
                             : e.kind == native::Event::Kind::touch_move ? PointerKind::move
                                                                          : PointerKind::cancel;
                    p.position = at;
                    p.pointer = static_cast<std::uint32_t>(e.pointer);
                    p.type = PointerType::touch;
                    p.button = MouseButton::left;
                    p.buttons = p.kind == PointerKind::up || p.kind == PointerKind::cancel ? 0 : 1;
                    in.events.emplace_back(p);
                    // A tap on what is being written asks for the keyboard again, after it was put away. (A drag scrolls and a
                    // long press chooses; neither asks.)
                    const auto now = std::chrono::steady_clock::now();
                    if (p.kind == PointerKind::down) d.tapping = Impl::Tapping{p.pointer, at, now};
                    else if (d.tapping && d.tapping->pointer == p.pointer) {
                        const bool stayed = std::abs(at.x - d.tapping->at.x) <= kTapSlop && std::abs(at.y - d.tapping->at.y) <= kTapSlop;
                        if (p.kind == PointerKind::up && stayed && now - d.tapping->since < kTapTime && writes_at(*d.runtime, at)) native::keyboard(true);
                        if (p.kind != PointerKind::move || !stayed) d.tapping.reset();
                    }
                    break;
                }
                case native::Event::Kind::key_down:
                case native::Event::Kind::key_up:
                    if (e.key == 4 && e.kind == native::Event::Kind::key_down) back = true;
                    if (const auto key = key_of(e.key))
                        in.events.emplace_back(KeyEvent{.kind = e.kind == native::Event::Kind::key_down ? KeyKind::down : KeyKind::up, .key = *key,
                                                        .mods = modifiers_of(e.meta)});
                    // What it writes follows it in the same frame (openmui: a key that writes is told so).
                    if (e.written != 0) {
                        std::string text;
                        mlibs::utf8::append(text, static_cast<char32_t>(e.written));
                        in.events.emplace_back(TextEvent{.text = std::move(text)});
                    }
                    break;
            }
        }
        if (ended) break;
        if (network_heard && !network_watched) {
            network_watched = true;
            native::watch_network();
        }
        // What the application wants over other applications is another (asked here, or in a press on the card).
        if (std::exchange(overlay_changed, false)) d.overlays();  // (an open card stays: what it shows it reads itself)
        if (d.card && d.card->moving) d.draws_card();
        if (!d.has_window || !d.resumed) {
            // Nothing is shown; what came with the pause — a finger lifted, a gesture taken back — is still taken, and
            // so is what other threads bring (a program's output): kept waiting, it would only pile up, and a program
            // that asks its terminal something would not be answered.
            if (!in.events.empty()) (void)d.runtime->frame(in);
            (void)d.runtime->queue().drain();
            continue;
        }
        const std::uint64_t before = d.runtime->semantic_revision();
        const FrameOutput out = d.runtime->frame(in);
        if (back && out.revision == before) {
            // Escape closed nothing: the person leaves, as Back does everywhere on Android. What the program holds
            // is kept for their return (Android 12 and later do the same for an application's first activity).
            native::leave();
        }
        animating = out.animating;
        next_timer = out.next_timer;
        d.show();
        // The soft keyboard is there while text is being written.
        if (const bool writing = d.runtime->text_input_rect().has_value(); writing != d.typing) {
            d.typing = writing;
            native::keyboard(writing);
        }
    }
    // What the program asked of the platform ends with it (it may be started again in the same process).
    wanted_overlay.reset();
    network_heard = {};
    d.round.reset();
    d.card.reset();
    native::log(std::format("{}: ended after {} frames", d.options.app, d.frames_shown));
    return 0;
}

}  // namespace omui
