module omui.host.opensal;

import std;
import omui.core;
import omui.view;
import omui.host.desktop;
import omui.agent;
import openas;
import mrender.raster;
import mrender.vector;
import mcpplibs.os;
import mlibs.compose;
import mlibs.rhi;
import openhal.link;
import openhal.display;
import osal.client;
import opensal.surface;
import opensal.keys;

namespace omui::host::opensal {

namespace {

namespace surface = ::opensal::surface;
namespace link = openhal::link;
namespace is = ::opensal::is;
namespace mod = ::opensal::mod;
namespace keys = ::opensal::keys;
using Clock = std::chrono::steady_clock;

constexpr std::string_view kText = "text/plain;charset=utf-8";
constexpr float            kLine = 40;                                       // logical pixels of a wheel's notch, as omui's other hosts
constexpr auto             kDoubleClick = std::chrono::milliseconds{500};
constexpr auto             kPatience = std::chrono::seconds{10};             // for the provider's first words of a window
constexpr auto             kReturns = std::chrono::seconds{15};              // a provider that is gone is looked for again so long
constexpr auto             kLooks = std::chrono::milliseconds{250};          // and so often
constexpr auto             kPaste = std::chrono::seconds{2};                 // for another program to give what it copied

// ── a provider's words as omui's ──

Modifiers mods_of(std::uint32_t held) {
    Modifiers mods;
    if (held & mod::shift) mods = mods | Modifier::shift;
    if (held & mod::ctrl) mods = mods | Modifier::ctrl;
    if (held & mod::alt) mods = mods | Modifier::alt;
    if (held & mod::super) mods = mods | Modifier::meta;
    return mods;
}

std::uint32_t mods_said(Modifiers held) {
    return (held.has(Modifier::shift) ? mod::shift : 0) | (held.has(Modifier::ctrl) ? mod::ctrl : 0) | (held.has(Modifier::alt) ? mod::alt : 0) |
           (held.has(Modifier::meta) ? mod::super : 0);
}

// The key that prints this without Shift, or that has this name.
Key key_named(std::uint32_t symbol) {
    if (symbol >= 'a' && symbol <= 'z') return static_cast<Key>(std::to_underlying(Key::a) + (symbol - 'a'));
    if (symbol >= 'A' && symbol <= 'Z') return static_cast<Key>(std::to_underlying(Key::a) + (symbol - 'A'));
    if (symbol >= '0' && symbol <= '9') return static_cast<Key>(std::to_underlying(Key::digit0) + (symbol - '0'));
    if (symbol >= keys::sym::f1 && symbol < keys::sym::f1 + 12) return static_cast<Key>(std::to_underlying(Key::f1) + (symbol - keys::sym::f1));
    if (symbol >= 0xffb0 && symbol <= 0xffb9) return static_cast<Key>(std::to_underlying(Key::digit0) + (symbol - 0xffb0));  // the pad's
    static constexpr std::array<std::pair<std::uint32_t, Key>, 47> named{{
        {keys::sym::enter, Key::enter}, {0xff8d, Key::enter}, {keys::sym::escape, Key::escape}, {keys::sym::back_space, Key::backspace},
        {keys::sym::tab, Key::tab}, {0xfe20, Key::tab}, {' ', Key::space}, {'-', Key::minus}, {'=', Key::equal}, {'[', Key::left_bracket},
        {']', Key::right_bracket}, {'\\', Key::backslash}, {';', Key::semicolon}, {'\'', Key::apostrophe}, {'`', Key::grave},
        {',', Key::comma}, {'.', Key::period}, {'/', Key::slash}, {keys::sym::insert, Key::insert}, {keys::sym::del, Key::delete_},
        {keys::sym::home, Key::home}, {keys::sym::end, Key::end}, {keys::sym::page_up, Key::page_up}, {keys::sym::page_down, Key::page_down},
        {keys::sym::left, Key::left}, {keys::sym::right, Key::right}, {keys::sym::up, Key::up}, {keys::sym::down, Key::down},
        {keys::sym::caps, Key::caps_lock}, {0xff61, Key::print_screen}, {0xff14, Key::scroll_lock}, {0xff13, Key::pause},
        {keys::sym::menu, Key::menu}, {keys::sym::shift, Key::shift}, {0xffe2, Key::shift}, {keys::sym::ctrl, Key::control},
        {0xffe4, Key::control}, {keys::sym::alt, Key::alt}, {keys::sym::altgr, Key::alt}, {0xffea, Key::alt}, {keys::sym::super, Key::meta},
        {0xffec, Key::meta}, {0xffab, Key::equal}, {0xffad, Key::minus}, {0xffaf, Key::slash}, {0xffae, Key::period}, {0xff9f, Key::delete_}}};
    const auto found = std::ranges::find(named, symbol, &std::pair<std::uint32_t, Key>::first);
    return found == named.end() ? Key::unknown : found->second;
}

// A key is known by what is printed on it, not by what Shift makes of it: what the layout has there where that is a key
// here, else what is there in the United States.
Key key_of(const surface::Key& key) {
    static const keys::Layout plain;
    if (const Key known = key_named(key.symbol); known != Key::unknown) return known;
    return key_named(plain.symbol(key.code, 0));
}

MouseButton button_of(std::uint32_t button) {
    namespace b = ::opensal::button;
    return button == b::left ? MouseButton::left : button == b::right ? MouseButton::right : button == b::middle ? MouseButton::middle : button == b::back ? MouseButton::back : button == b::forward ? MouseButton::forward : MouseButton::none;
}
std::uint32_t button_said(MouseButton button) {
    namespace b = ::opensal::button;
    return button == MouseButton::right ? b::right : button == MouseButton::middle ? b::middle : button == MouseButton::back ? b::back : button == MouseButton::forward ? b::forward : b::left;
}

Point place_of(std::uint32_t x, std::uint32_t y) { return {static_cast<float>(::opensal::logical(x)), static_cast<float>(::opensal::logical(y))}; }

// A conversation with one who reads the program (opensal §13): lines, in messages as long as the connection carries.
class ReaderWire final : public agent::Wire {
public:
    explicit ReaderWire(std::uintptr_t connection) : end_(connection) {}
    std::string read() override {
        while (auto received = end_.receive())
            if (!received->bytes.empty()) return {reinterpret_cast<const char*>(received->bytes.data()), received->bytes.size()};
        return {};
    }
    bool write(std::string_view bytes) override {
        for (; !bytes.empty(); bytes.remove_prefix(std::min(bytes.size(), link::End::kMostBytes)))
            if (!end_.send(std::as_bytes(std::span(bytes.substr(0, link::End::kMostBytes))))) return false;
        return true;
    }
    void shutdown() override { end_.shut(); }

private:
    link::End end_;
};
openas::Effect effect_of(surface::May most) {
    switch (most) {
        case surface::May::read: return openas::Effect::read;
        case surface::May::reversible: return openas::Effect::reversible;
        case surface::May::irreversible: return openas::Effect::irreversible;
        case surface::May::external: return openas::Effect::external;
    }
    return openas::Effect::read;
}

class SurfaceWindow;

// ── the provider, and all the windows of this program ──

class Surfaces final : public WindowSystem {
public:
    std::expected<void, std::string> start(std::string_view) override;
    void hold() override { ++holders_; }
    void release() override { --holders_, stop(); }
    void stop() override;
    std::expected<std::unique_ptr<SystemWindow>, std::string> open(const Opening& opening) override;
    bool own_framebuffer() override { return true; }
    // A border of the program's own is drawn clear around: a surface without the system's border keeps its picture's
    // opacity (`SurfaceWindow::transparent`), the CPU's pictures and the card's.
    bool claims_see_through() override { return true; }
    std::vector<Polled> poll(std::span<SystemWindow* const> windows, bool wait, std::optional<std::chrono::milliseconds> timeout) override;
    bool input_waiting() override;
    void wake() override;
    void read_clipboard(std::function<void(std::string)> take) override;
    void set_clipboard(std::string_view text) override;
    bool lock_pointer(bool held) override;
    std::optional<bool> dark() override { return looks_.dark == surface::Known::unknown ? std::nullopt : std::optional(looks_.dark == surface::Known::yes); }

    bool takes_device() const noexcept override { return takes_devices_; }
    void takes_devices(bool on) { takes_devices_ = on; }

    [[nodiscard]] const surface::Looks& looks() const { return looks_; }
    void shown_by(Reach provider) { provider_ = std::move(provider); }

private:
    friend class SurfaceWindow;

    void returns();
    void hears();                                                            // what has come, each to the window it is about
    void hears(const surface::Message& message, std::span<link::Held> handles);
    bool waits(std::optional<Clock::time_point> until);                      // for a word of the provider's, or `wake`; whether one came
    bool has(std::string_view part) const { return to_ && std::ranges::contains(to_->hello().parts, part); }
    template <class M> bool say(const M& message, std::span<const link::Held> handles = {}) { return to_ && to_->say(message, handles); }

    Reach                                   provider_;
    bool                                    takes_devices_ = false;
    std::mutex                              mutex_;
    std::condition_variable                 rung_;
    bool                                    bell_ = false, woken_ = false;
    std::shared_ptr<osal::client::Surfaces> to_;                             // … whose thread rings that bell: it goes first
    std::vector<SurfaceWindow*>             windows_;
    int                                     holders_ = 0;
    std::optional<Clock::time_point>        gone_since_;                     // the provider is looked for since then
    Clock::time_point                       looked_{};
    bool                                    ended_ = false;                  // it said that this is the end
    std::uint64_t                           act_ = 0;                        // the person's last, for what is asked by one
    std::uint32_t                           typed_to_ = 0;                   // the surface
    surface::Looks                                   looks_;
    // The clipboard: what this program put there, and what another did.
    std::uint64_t                           offers_ = 0;
    std::optional<std::string>              mine_;
    surface::Offer                                   theirs_;
    // Who waits for what another program copied, and until when.
    std::vector<std::function<void(std::string)>> takes_;
    Clock::time_point                             asked_until_{};
    void given(std::string text) {
        for (const auto& take : std::exchange(takes_, {})) take(text);
    }
};
Surfaces& surfaces() {
    static Surfaces one;
    return one;
}

// ── a window ──

class SurfaceWindow final : public SystemWindow {
public:
    SurfaceWindow(Surfaces& of, const Opening& opening)
        : of_{of}, framed_{!opening.framework || !of.has(::opensal::part::border)}, resizable_{opening.resizable}, parent_{static_cast<SurfaceWindow*>(opening.parent)},
          open_{.modal = opening.modal, .bordered = framed_, .title = opening.title, .name = opening.title, .width = pixels(opening.size.width), .height = pixels(opening.size.height)} {
        of_.windows_.push_back(this);
        opens();
    }
    ~SurfaceWindow() override {
        std::erase(of_.windows_, this);
        if (of_.typed_to_ == surface_->number()) of_.typed_to_ = 0;
    }

    WindowState state() override {
        const auto flags = stood_.flags;
        return flags & is::put_away ? WindowState::minimized : flags & is::whole_screen ? WindowState::fullscreen : flags & is::maximised ? WindowState::maximized : WindowState::normal;
    }
    Size  logical_size() override { return {static_cast<float>(stood_.wide) / pixel_scale(), static_cast<float>(stood_.high) / pixel_scale()}; }
    float pixel_scale() override { return static_cast<float>(stood_.density) / static_cast<float>(::opensal::kDensity); }
    double refresh_hz() override { return stood_.refresh / 1000.0; }
    bool  has_keyboard_focus() override { return (stood_.flags & is::typed_to) != 0; }
    // A border of the program's own lies upon what is behind the window: the provider keeps a picture's opacity then.
    bool  transparent() override { return !framed_; }

    void show() override {}
    void minimize() override { becomes(surface::As::put_away); }
    void toggle_maximize() override { becomes(state() == WindowState::maximized ? surface::As::placed : surface::As::maximised); }
    void set_fullscreen(bool on) override { becomes(on ? surface::As::whole_screen : surface::As::placed); }
    // A surface says when it is opened who draws its border (opensal §4.1), and it stays so.
    void set_framed(bool) override {}
    bool menu(Point at) override { return !framed_ && of_.say(surface::Menu{surface_->number(), pixels(at.x), pixels(at.y), of_.act_}); }
    bool set_parts(std::span<const WindowPart> parts) override {
        if (framed_) return false;
        parts_.assign(parts.begin(), parts.end());
        tells_parts();
        return true;
    }
    void text_input(std::optional<Rect> caret) override {
        surface::Typing typing{.surface = surface_->number(), .wanted = caret.has_value()};
        if (caret) typing.x = pixels(caret->x), typing.y = pixels(caret->y), typing.width = std::max(1u, pixels(caret->width)), typing.height = std::max(1u, pixels(caret->height));
        const std::array<std::uint32_t, 5> said{typing.wanted, typing.x, typing.y, typing.width, typing.height};
        if (std::exchange(typing_, said) != said) of_.say(typing);
    }
    void cursor(std::string_view shape) override {
        if (shape == shape_) return;
        shape_ = std::string(shape);
        auto name = shape_;
        std::ranges::replace(name, '_', '-');
        of_.say(surface::Cursor{.surface = surface_->number(), .name = name == "none" ? std::string() : std::string(::opensal::cursor_named(name))});
    }

    // A frame is taken at once, and shown when the provider has shown the one before.
    bool held_to_refresh() override { return false; }
    void present(const mrender::raster::Surface& frame, std::optional<std::span<const mrender::RowSpan>> rows) override {
        if (frame.width() <= 0 || frame.height() <= 0) return;
        if (sized(frame) || !rows) keeps(frame, {0, height_});
        else
            for (const mrender::RowSpan band : *rows) keeps(frame, band);
        whole_ = true;
        shows();
    }
    void present_band(const mrender::raster::Surface& frame, mrender::RowSpan band) override {
        sized(frame);
        keeps(frame, band);
        whole_ = band.bottom >= height_;
        shows();
    }
    mlibs::rhi::Target device_target() override {
        drawn_ = {of_.to_, surface_->number(), [this]() -> const osal::client::Window& { return of_.hears(), *surface_; }};
        return {reinterpret_cast<std::uintptr_t>(&drawn_)};
    }
    void release_framebuffer() override { by_device_ = true, owed_.clear(); }
    bool take_framebuffer() override { return by_device_ = false, true; }
    std::expected<mrender::raster::Surface, std::string> read_back() override {
        if (pixels_.empty()) return std::unexpected("nothing shown yet");
        mrender::raster::Surface out(width_, height_);
        for (int y = 0; y < height_; ++y)
            std::ranges::transform(std::span(pixels_).subspan(static_cast<std::size_t>(y) * static_cast<std::size_t>(width_), static_cast<std::size_t>(width_)), out.row(y), [](std::uint32_t p) {
                return mrender::raster::Rgba8{static_cast<std::uint8_t>(p >> 16), static_cast<std::uint8_t>(p >> 8), static_cast<std::uint8_t>(p), static_cast<std::uint8_t>(p >> 24)};
            });
        return out;
    }

    bool read_by(std::string_view protocol, Readers came) override {
        protocol_ = std::string(protocol), readers_ = std::move(came);
        speaks();
        return of_.has(::opensal::part::subject);
    }

    void synthesize(std::span<const InputEvent> events) override;

private:
    friend class Surfaces;

    // Opened with the provider there is: the first, or another after that one was gone. What it is told is what it was told
    // before, and the picture the person had is shown at once.
    void opens() {
        if (opened_) open_.width = std::max(1u, pixels(logical_size().width)), open_.height = std::max(1u, pixels(logical_size().height));
        surface::Open open = open_;
        open.of = parent_ && parent_->surface_ ? parent_->surface_->number() : 0;
        surface_ = std::make_unique<osal::client::Window>(of_.to_, open);
        if (!resizable_) of_.say(surface::Limits{surface_->number(), open.width, open.height, open.width, open.height});
        if (!std::exchange(opened_, false)) return;
        speaks();
        areas_.clear(), tells_parts();
        shape_.clear();
        if (std::exchange(typing_, {})[0]) of_.say(surface::Typing{.surface = surface_->number(), .wanted = true});
        if (!pixels_.empty()) owed_.assign(1, {0, 0, width_, height_});
        if (buttons_) buttons_ = 0, event(PointerEvent{.kind = PointerKind::cancel, .position = at_});
    }
    void speaks() {
        if (readers_ && of_.has(::opensal::part::subject)) of_.say(surface::Speaks{.protocol = protocol_, .surface = surface_->number()});
    }
    static std::uint32_t pixels(float logical) { return static_cast<std::uint32_t>(std::max(0.0f, std::round(logical))); }
    void becomes(surface::As as) { of_.say(surface::Become{surface_->number(), as, of_.act_}); }
    // The picture is kept in the frame's size. Another size is another picture: what was owed of the one before is not its.
    bool sized(const mrender::raster::Surface& frame) {
        if (width_ == frame.width() && height_ == frame.height()) return false;
        width_ = frame.width(), height_ = frame.height(), whole_ = false, owed_.clear();
        pixels_.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_), 0);
        return true;
    }
    void keeps(const mrender::raster::Surface& frame, mrender::RowSpan band) {
        const int top = std::clamp(band.top, 0, height_), bottom = std::clamp(band.bottom, top, height_);
        if (bottom <= top) return;
        for (int y = top; y < bottom; ++y)
            std::transform(frame.row(y), frame.row(y) + width_, pixels_.begin() + static_cast<std::ptrdiff_t>(y) * width_, [](const mrender::raster::Rgba8& p) {
                return std::uint32_t{p.a} << 24 | std::uint32_t{p.r} << 16 | std::uint32_t{p.g} << 8 | std::uint32_t{p.b};
            });
        owed_.push_back({0, top, width_, bottom - top});
    }
    // What was drawn and is not shown yet, where one can be now. One drawn for another size than the window has by now is
    // not: the next is on its way.
    void shows() {
        if (by_device_ || owed_.empty() || !whole_ || !surface_->ready()) return;
        if (surface_->state().wide != static_cast<std::uint32_t>(width_) || surface_->state().high != static_cast<std::uint32_t>(height_)) return;
        const auto canvas = surface_->next();
        if (!canvas) return;
        const auto copies = [&](const ::opensal::Rect& r) {
            for (int y = r.y; y < r.y + r.height; ++y)
                std::copy_n(pixels_.begin() + static_cast<std::ptrdiff_t>(y) * width_ + r.x, r.width, canvas->row(static_cast<std::uint32_t>(y)) + r.x);
        };
        // What is owed anew holds of what was missed as well: it is not copied twice.
        const auto within = [](const ::opensal::Rect& r, const ::opensal::Rect& of) { return r.x >= of.x && r.y >= of.y && r.x + r.width <= of.x + of.width && r.y + r.height <= of.y + of.height; };
        for (const auto& r : canvas->stale)
            if (std::ranges::none_of(owed_, [&](const auto& each) { return within(r, each); })) copies(r);
        for (const auto& r : owed_) copies(r);
        surface_->show(std::exchange(owed_, {}));
    }
    void tells_parts() {
        if (framed_) return;
        namespace area = openhal::display::area;
        std::vector<std::uint32_t> said;
        const auto tell = [&](std::uint32_t what, const Rect& r) {
            said.push_back(what);
            const auto left = pixels(r.x), top = pixels(r.y);                // whole logical pixels, each edge the nearest
            said.append_range(std::array{left, top, pixels(r.x + r.width) - left, pixels(r.y + r.height) - top});
        };
        for (const WindowPart& part : parts_) {
            switch (part.area) {
                case WindowArea::client: break;
                case WindowArea::drag: tell(area::move, part.rect); break;
                case WindowArea::resize_top_left: tell(area::top_left, part.rect); break;
                case WindowArea::resize_top: tell(area::top, part.rect); break;
                case WindowArea::resize_top_right: tell(area::top_right, part.rect); break;
                case WindowArea::resize_right: tell(area::right, part.rect); break;
                case WindowArea::resize_bottom_right: tell(area::bottom_right, part.rect); break;
                case WindowArea::resize_bottom: tell(area::bottom, part.rect); break;
                case WindowArea::resize_bottom_left: tell(area::bottom_left, part.rect); break;
                case WindowArea::resize_left: tell(area::left, part.rect); break;
            }
        }
        if (std::exchange(areas_, said) != said) of_.say(surface::Areas{surface_->number(), std::move(said)});
    }

    void hears(const surface::Message& message);
    void event(InputEvent event) { polled_.events.push_back(std::move(event)); }
    void stands(const surface::State& before);
    PointerEvent pointer(PointerKind kind, std::uint32_t x, std::uint32_t y, std::uint32_t mods);
    Polled takes() { return std::exchange(polled_, {}); }

    Surfaces&             of_;
    bool                  framed_, resizable_;
    SurfaceWindow*        parent_;
    surface::Open         open_;
    std::unique_ptr<osal::client::Window> surface_;
    Polled                polled_;
    surface::State        stood_;                                            // as it was told last
    bool                  told_end_ = false;                                 // that nothing shows it any more
    bool                  opened_ = false;                                   // the provider has said how it is
    // The picture as it was presented last: blue, green, red, opacity.
    std::vector<std::uint32_t>   pixels_;
    int                          width_ = 0, height_ = 0;
    bool                         whole_ = false;
    std::vector<::opensal::Rect> owed_;
    bool                         by_device_ = false;                         // a device shows its pictures
    Drawn                        drawn_;
    std::vector<WindowPart>      parts_;
    std::vector<std::uint32_t>   areas_;
    std::array<std::uint32_t, 5> typing_{};
    std::string                  shape_;
    std::string                  protocol_;                                  // what the program says of itself, and to whom
    Readers                      readers_;
    // The pointer.
    Point             at_{};
    std::uint32_t     buttons_ = 0;
    std::uint8_t      clicks_ = 0;
    std::uint64_t     pressed_when_ = 0;
    Point             pressed_at_{};
    MouseButton       pressed_ = MouseButton::none;
};

PointerEvent SurfaceWindow::pointer(PointerKind kind, std::uint32_t x, std::uint32_t y, std::uint32_t mods) {
    PointerEvent p;
    p.kind = kind;
    p.position = place_of(x, y);
    p.movement = {p.position.x - at_.x, p.position.y - at_.y};
    p.buttons = buttons_;
    p.mods = mods_of(mods);
    at_ = p.position;
    return p;
}

// What is other in how the window stands, told as the events a system has for it.
void SurfaceWindow::stands(const surface::State& before) {
    const surface::State& now = surface_->state();
    const auto   changed = before.flags ^ now.flags;
    if (before.wide != now.wide || before.high != now.high || before.density != now.density) event(ResizeEvent{logical_size(), pixel_scale()});
    if (changed & is::typed_to) {
        event(FocusEvent{(now.flags & is::typed_to) != 0});
        if (now.flags & is::typed_to) of_.typed_to_ = surface_->number();
        else if (of_.typed_to_ == surface_->number()) of_.typed_to_ = 0;
    }
    if (changed & (is::put_away | is::whole_screen | is::maximised)) polled_.state = state();
    if (changed & is::seen) polled_.shown = (now.flags & is::seen) != 0;
}

void SurfaceWindow::hears(const surface::Message& message) {
    if (surface_->hear(message)) {
        if (surface_->gone() && !of_.to_->over()) polled_.quit = true, event(CloseRequestEvent{});
        if (std::holds_alternative<surface::State>(message)) {
            opened_ = true;
            // The first there ever is says how the window begins; what is other after it is told, also by another provider.
            const surface::State before = std::exchange(stood_, surface_->state());
            if (before.wide != 0) stands(before);
            else if (surface_->state().flags & is::typed_to) of_.typed_to_ = surface_->number(), event(FocusEvent{true});
        }
        return shows();
    }
    std::visit([&]<class M>(const M& m) {
        if constexpr (requires { m.act; } && !std::same_as<M, surface::Offer> && !std::same_as<M, surface::Ask>)
            if (m.act) of_.act_ = m.act;
        if constexpr (std::same_as<M, surface::Asked>) {
            polled_.quit = true;
            event(CloseRequestEvent{});
            of_.say(surface::Stay{surface_->number()});                                // the application says whether it goes: it has been heard
        } else if constexpr (std::same_as<M, surface::Key>) {
            KeyEvent key;
            key.kind = m.press == surface::Press::up ? KeyKind::up : KeyKind::down;
            key.key = key_of(m);
            key.mods = mods_of(m.modifiers);
            key.repeat = m.press == surface::Press::repeated;
            if (key.key != Key::unknown) event(key);
        } else if constexpr (std::same_as<M, surface::Pointer>) {
            const MouseButton button = button_of(m.button);
            const auto        bit = button == MouseButton::none ? 0u : 1u << (std::to_underlying(button) - 1);
            switch (m.does) {
                case surface::Does::comes: at_ = place_of(m.x, m.y); [[fallthrough]];
                case surface::Does::moves: event(pointer(PointerKind::move, m.x, m.y, m.modifiers)); break;
                case surface::Does::presses: {
                    buttons_ |= bit;
                    const Point at = place_of(m.x, m.y);
                    const bool  again = button == pressed_ && m.when - pressed_when_ < static_cast<std::uint64_t>(std::chrono::nanoseconds(kDoubleClick).count()) &&
                                       std::abs(at.x - pressed_at_.x) < 5 && std::abs(at.y - pressed_at_.y) < 5;
                    clicks_ = again ? static_cast<std::uint8_t>(clicks_ + 1) : 1;
                    pressed_ = button, pressed_when_ = m.when, pressed_at_ = at;
                    PointerEvent p = pointer(PointerKind::down, m.x, m.y, m.modifiers);
                    p.button = button, p.clicks = clicks_;
                    event(p);
                    break;
                }
                case surface::Does::lets_go: {
                    buttons_ &= ~bit;
                    PointerEvent p = pointer(PointerKind::up, m.x, m.y, m.modifiers);
                    p.button = button, p.clicks = std::max<std::uint8_t>(clicks_, 1);
                    event(p);
                    break;
                }
                case surface::Does::leaves: event(pointer(PointerKind::leave, m.x, m.y, m.modifiers)); break;
            }
        } else if constexpr (std::same_as<M, surface::Moved>) {
            PointerEvent p;
            p.position = at_, p.movement = place_of(m.right, m.down), p.buttons = buttons_;
            event(p);
        } else if constexpr (std::same_as<M, surface::Wheel>) {
            const auto right = static_cast<std::int32_t>(m.right), down = static_cast<std::int32_t>(m.down);
            WheelEvent wheel;
            wheel.position = place_of(m.x, m.y);
            wheel.delta = {static_cast<float>(right) / 120 * kLine, static_cast<float>(down) / 120 * kLine};
            wheel.precise = right % 120 != 0 || down % 120 != 0;
            wheel.mods = mods_of(m.modifiers);
            event(wheel);
        } else if constexpr (std::same_as<M, surface::Touch> || std::same_as<M, surface::Pen>) {
            PointerEvent p;
            p.position = place_of(m.x, m.y);
            p.kind = m.does == surface::Does::presses ? PointerKind::down : m.does == surface::Does::lets_go ? PointerKind::up : m.does == surface::Does::leaves ? (std::same_as<M, surface::Pen> ? PointerKind::leave : PointerKind::cancel) : PointerKind::move;
            p.button = MouseButton::left;
            if constexpr (std::same_as<M, surface::Touch>) p.type = PointerType::touch, p.pointer = m.finger;
            else p.type = PointerType::pen, p.buttons = (m.flags & surface::pen::touches) != 0;
            if (m.pressure) p.pressure = static_cast<float>(m.pressure) / 65535.0f;
            event(p);
        } else if constexpr (std::same_as<M, surface::Text>) {
            if (m.typed) {
                if (!m.text.empty()) event(TextEvent{m.text});
            } else event(PreeditEvent{.text = m.text, .cursor_begin = static_cast<std::int32_t>(m.begin), .cursor_end = static_cast<std::int32_t>(m.end)});
        }
    }, message);
}

// Events as if the provider had said them: through the words above, which a person's go through.
void SurfaceWindow::synthesize(std::span<const InputEvent> events) {
    const auto when = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count());
    const auto number = surface_->number();
    for (const InputEvent& each : events)
        std::visit([&]<class E>(const E& e) {
            if constexpr (std::same_as<E, PointerEvent>) {
                surface::Pointer p{.surface = number, .when = when, .x = ::opensal::fine(e.position.x), .y = ::opensal::fine(e.position.y), .modifiers = mods_said(e.mods)};
                p.does = e.kind == PointerKind::down ? surface::Does::presses : e.kind == PointerKind::up ? surface::Does::lets_go : e.kind == PointerKind::leave ? surface::Does::leaves : surface::Does::moves;
                if (p.does == surface::Does::presses || p.does == surface::Does::lets_go) p.button = button_said(e.button);
                hears(p);
            } else if constexpr (std::same_as<E, WheelEvent>)
                hears(surface::Wheel{.surface = number, .when = when, .x = ::opensal::fine(e.position.x), .y = ::opensal::fine(e.position.y),
                            .right = static_cast<std::uint32_t>(std::lround(e.delta.x / kLine * 120)), .down = static_cast<std::uint32_t>(std::lround(e.delta.y / kLine * 120)), .modifiers = mods_said(e.mods)});
            else if constexpr (std::same_as<E, TextEvent>) hears(surface::Text{number, true, e.text, 0, 0});
            else if constexpr (std::same_as<E, CloseRequestEvent>) polled_.quit = true, event(e);
            else if constexpr (!std::same_as<E, ResizeEvent> && !std::same_as<E, FocusEvent>) event(e);
        }, each);
    of_.wake();
}

// ── the provider ──

std::expected<void, std::string> Surfaces::start(std::string_view) {
    if (to_ && !to_->over()) return {};
    const auto rings = [this] {
        {
            const std::lock_guard held{mutex_};
            bell_ = true;
        }
        rung_.notify_all();
    };
    auto met = provider_ ? provider_().and_then([&](link::Provider provider) { return osal::client::Surfaces::at(std::move(provider), rings); }) : osal::client::Surfaces::open(rings);
    if (!met) return std::unexpected(met.error());
    to_ = *std::move(met);
    theirs_ = {}, mine_.reset(), ended_ = false, typed_to_ = 0, act_ = 0;
    return {};
}

void Surfaces::stop() {
    if (holders_ > 0 || !windows_.empty()) return;
    to_.reset(), gone_since_.reset(), ended_ = false;
}

std::expected<std::unique_ptr<SystemWindow>, std::string> Surfaces::open(const Opening& opening) {
    if (auto met = start({}); !met) return std::unexpected(met.error());
    auto window = std::make_unique<SurfaceWindow>(*this, opening);
    // It has a size once the provider has said one.
    for (const auto until = Clock::now() + kPatience; !window->opened_;) {
        if (window->surface_->gone()) return std::unexpected(std::format("no window is given: {}", *window->surface_->gone()));
        if (to_->over()) return std::unexpected("the surfaces' provider is gone");
        if (!waits(until)) return std::unexpected("the surfaces' provider says nothing of the window");
        hears();
    }
    return window;
}

bool Surfaces::waits(std::optional<Clock::time_point> until) {
    std::unique_lock held{mutex_};
    const auto come = [&] { return bell_ || woken_; };
    if (until) (void)rung_.wait_until(held, *until, come);
    else rung_.wait(held, come);
    return std::exchange(bell_, false) | std::exchange(woken_, false);
}

void Surfaces::hears() {
    if (!to_) return;
    std::vector<link::Held> handles;
    while (auto message = to_->next(&handles)) hears(*message, handles), handles.clear();
    if (to_->over()) returns();
}

// The provider is gone: a desktop that is started anew has its programs' windows back, as they were. One that ended the
// conversation with a reason has ended it, and so has one that does not come again.
void Surfaces::returns() {
    const auto now = Clock::now();
    if (!gone_since_) gone_since_ = now, looked_ = {};
    if (!ended_ && now - *gone_since_ < kReturns) {
        if (now - looked_ < kLooks) return;
        looked_ = now;
        if (!start({})) return;
        gone_since_.reset();
        for (SurfaceWindow* window : windows_) window->opens();
        return;
    }
    for (SurfaceWindow* window : windows_)
        if (!std::exchange(window->told_end_, true)) window->polled_.quit = true, window->event(CloseRequestEvent{});
}

void Surfaces::hears(const surface::Message& message, std::span<link::Held> handles) {
    if (std::holds_alternative<openhal::provider::Ended>(message)) ended_ = true;
    else if (const auto* looks = std::get_if<surface::Looks>(&message)) {
        looks_ = *looks;
        for (SurfaceWindow* window : windows_) window->polled_.appearance = true;
    } else if (const auto* offer = std::get_if<surface::Offer>(&message)) {
        if (offer->place == surface::Place::clipboard) theirs_ = *offer, mine_.reset();
    } else if (const auto* ask = std::get_if<surface::Ask>(&message)) {
        const bool there = mine_ && ask->number == offers_ && ask->type == kText;
        osal::client::give(*to_, *ask, there ? std::optional(std::as_bytes(std::span(*mine_))) : std::nullopt);
    } else if (const auto* reader = std::get_if<surface::Reader>(&message)) {
        // The program is read as a whole: of its windows, the first says where the others are.
        const auto window = std::ranges::find_if(windows_, [&](const SurfaceWindow* each) { return each->readers_ && each->protocol_ == reader->protocol; });
        if (window != windows_.end() && !handles.empty())
            (*window)->readers_({.actor = reader->who, .most = effect_of(reader->most)}, std::make_unique<ReaderWire>(handles.front().release().h));
    } else if (const auto* give = std::get_if<surface::Give>(&message)) {
        const auto bytes = osal::client::content(*give, handles);
        given(bytes ? std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size()) : std::string());
    } else
        for (SurfaceWindow* window : std::vector(windows_)) {
            const auto about = std::visit([]<class M>(const M& m) -> std::uint32_t {
                if constexpr (std::same_as<M, openhal::provider::Gone>) return m.number;
                else if constexpr (requires { m.surface; }) return m.surface;
                else return 0;
            }, message);
            if (about == window->surface_->number()) window->hears(message);
        }
}

std::vector<Polled> Surfaces::poll(std::span<SystemWindow* const> windows, bool wait, std::optional<std::chrono::milliseconds> timeout) {
    hears();
    const auto waiting = [&] {
        return std::ranges::any_of(windows, [](SystemWindow* each) {
            const Polled& polled = static_cast<SurfaceWindow*>(each)->polled_;
            return !polled.events.empty() || polled.quit || polled.state || polled.shown || polled.appearance;
        });
    };
    // While the provider is gone it is looked for again and again.
    if (gone_since_ && !ended_ && windows_.size()) timeout = std::min(timeout.value_or(kLooks), kLooks);
    std::optional<Clock::time_point> until = timeout ? std::optional(Clock::now() + *timeout) : std::nullopt;
    if (!takes_.empty()) until = std::min(until.value_or(asked_until_), asked_until_);
    if (wait && !waiting() && waits(until)) hears();
    // One that does not give what it copied has given nothing.
    if (!takes_.empty() && Clock::now() >= asked_until_) given({});
    std::vector<Polled> out;
    for (SystemWindow* window : windows) out.push_back(static_cast<SurfaceWindow*>(window)->takes());
    return out;
}

bool Surfaces::input_waiting() {
    hears();
    return std::ranges::any_of(windows_, [](const SurfaceWindow* window) { return !window->polled_.events.empty(); });
}

void Surfaces::wake() {
    {
        const std::lock_guard held{mutex_};
        woken_ = true;
    }
    rung_.notify_all();
}

// What another program copied is asked of it; it is given for an act of the person's alone (opensal §5), and comes by a poll.
void Surfaces::read_clipboard(std::function<void(std::string)> take) {
    if (mine_) return take(*mine_);
    if (!has(::opensal::part::clipboard) || !std::ranges::contains(theirs_.types, kText)) return take({});
    takes_.push_back(std::move(take));
    if (takes_.size() > 1) return;  // asked already
    asked_until_ = Clock::now() + kPaste;
    if (!say(surface::Ask{theirs_.number, std::string(kText), act_})) given({});
}

void Surfaces::set_clipboard(std::string_view text) {
    mine_ = std::string(text);
    if (has(::opensal::part::clipboard)) say(surface::Offer{.number = ++offers_, .act = act_, .types = {std::string(kText)}});
}

bool Surfaces::lock_pointer(bool held) {
    return typed_to_ != 0 && has(::opensal::part::lock) && say(surface::Hold{typed_to_, held, false, held ? act_ : 0});
}

// ── the person's appearance ──

class LooksWatch final : public AppearanceWatch {
public:
    std::optional<Appearance> first(std::chrono::milliseconds) override { return take(); }
    std::optional<Appearance> take() override {
        const surface::Looks& looks = surfaces().looks();
        const auto   known = [](surface::Known k) { return k == surface::Known::unknown ? std::nullopt : std::optional(k == surface::Known::yes); };
        const std::pair now{looks.dark, looks.still};
        if (std::exchange(told_, now) == now) return std::nullopt;
        return Appearance{known(looks.dark), known(looks.still)};
    }

private:
    std::pair<surface::Known, surface::Known> told_{surface::Known::unknown, surface::Known::unknown};
};

class SurfaceServices final : public SystemServices {
public:
    std::unique_ptr<AppearanceWatch> appearance(std::function<void()>) override { return std::make_unique<LooksWatch>(); }
};

}  // namespace

void shown_by(Reach provider) { surfaces().shown_by(std::move(provider)); }

void takes_devices(bool on) { surfaces().takes_devices(on); }

void install() {
    static const WindowService windows{.name = "opensal", .system = +[]() -> WindowSystem& { return surfaces(); }};
    static const SystemService services{.name = "opensal", .open = +[]() -> std::unique_ptr<SystemServices> { return std::make_unique<SurfaceServices>(); }};
    mlibs::compose::Composition& composition = mlibs::compose::process();
    if (composition.get(windows_slot) != &windows) (void)composition.install(windows_slot, windows, windows.name);
    if (!composition.get(services_slot)) (void)composition.install(services_slot, services, services.name);
}

bool named() { return !mcpplibs::os::env::get(std::string(::opensal::kVariable)).value_or("").empty(); }

bool install_where_named() {
    if (!named()) return false;
    install();
    return true;
}

}  // namespace omui::host::opensal
