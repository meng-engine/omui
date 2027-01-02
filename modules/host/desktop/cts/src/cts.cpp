module omui.host.desktop.cts;

import std;
import omui.core;
import omui.view;
import mrender.raster;
import mrender.vector;

namespace omui::host::cts {

namespace {

using mlibs::cts::Case;
using mlibs::cts::Check;
using mlibs::cts::Level;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// Windows of the probe's system, and everything that came for them.
struct Table {
    const Probe&                               probe;
    WindowSystem&                              system;
    std::vector<std::unique_ptr<SystemWindow>> windows;
    std::vector<std::vector<Polled>>           come;

    explicit Table(const Probe& of) : probe(of), system(of.system()) {}
    ~Table() {
        windows.clear();
        system.stop();
    }

    SystemWindow* open(Check& check, Opening opening = {}) {
        if (opening.title.empty()) opening.title = std::format("window {}", windows.size() + 1);
        if (opening.size.width == 0) opening.size = {320, 200};
        opening.framebuffer = opening.framebuffer || system.own_framebuffer();
        auto made = system.open(opening);
        if (!check.that(made.has_value(), made ? "" : made.error())) return nullptr;
        windows.push_back(*std::move(made));
        come.emplace_back();
        if (probe.opened) probe.opened(*windows.back());
        windows.back()->show();
        turn();
        return windows.back().get();
    }
    void turn(std::chrono::milliseconds most = 10ms) {
        std::vector<SystemWindow*> all;
        for (const auto& window : windows) all.push_back(window.get());
        auto polled = system.poll(all, true, most);
        for (std::size_t i = 0; i < polled.size(); ++i) come[i].push_back(std::move(polled[i]));
        if (probe.rests) probe.rests();
    }
    // Until it is so, at most so long.
    bool until(auto is_so, std::chrono::milliseconds most = 5s) {
        for (const auto end = Clock::now() + most; Clock::now() < end; turn())
            if (is_so()) return true;
        return is_so();
    }
    template <class E> std::vector<E> events(std::size_t window = 0) const {
        std::vector<E> all;
        for (const Polled& polled : come[window])
            for (const InputEvent& event : polled.events)
                if (const auto* found = std::get_if<E>(&event)) all.push_back(*found);
        return all;
    }
    void forgets() {
        for (auto& each : come) each.clear();
    }
    // What a person sees of it is this.
    bool shows(SystemWindow& window, const mrender::raster::Surface& picture) {
        return until([&] {
            const auto seen = probe.hands.sees(window);
            return seen && seen->width() == picture.width() && seen->height() == picture.height() && std::ranges::equal(seen->pixels(), picture.pixels());
        });
    }
};

mrender::raster::Surface picture(SystemWindow& window, std::uint8_t shade) {
    const Size  size = window.logical_size();
    const float scale = window.pixel_scale();
    mrender::raster::Surface out(static_cast<int>(std::lround(size.width * scale)), static_cast<int>(std::lround(size.height * scale)));
    for (int y = 0; y < out.height(); ++y)
        for (int x = 0; x < out.width(); ++x) out.at(x, y) = {static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), shade, 255};
    return out;
}

}  // namespace

void declare(const Probe& probe, mlibs::cts::Against who, std::source_location at) {
    const auto shared = std::make_shared<Probe>(probe);
    who.has = [shared](std::string_view what) {
        const Hands& h = shared->hands;
        return what == "points" ? h.points && h.presses : what == "turns" ? static_cast<bool>(h.turns) : what == "strikes" ? static_cast<bool>(h.strikes) : what == "writes" ? static_cast<bool>(h.writes) :
               what == "resizes" ? static_cast<bool>(h.resizes) : what == "closes" ? static_cast<bool>(h.closes) : what == "others" ? h.copies && h.pastes : what == "sees" ? static_cast<bool>(h.sees) :
               what == "arranges" ? shared->arranges : false;
    };
    mlibs::cts::against(std::move(who), [&] {
        const auto add = [&](std::string id, std::vector<std::string> needs, std::function<void(Check&, Table&)> body, Level level = Level::semantic) {
            mlibs::cts::declare({.id = std::move(id), .contract = std::string(contract), .level = level, .needs = std::move(needs), .body = [shared, body = std::move(body)](Check& check) {
                Table table(*shared);
                body(check, table);
            }}, at);
        };

        add("window.open", {}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            const Size size = window->logical_size();
            check.that(size.width >= 1 && size.height >= 1 && window->pixel_scale() > 0, std::format("{} by {} at {}", size.width, size.height, window->pixel_scale()));
            check.that(window->refresh_hz() >= 0, "a rate, or none");
            check.that(window->state() != WindowState::minimized, "it is not put away");
            check.that(!window->read_back().has_value(), "nothing is shown before anything is");
        });
        add("window.apart", {"points"}, [](Check& check, Table& table) {
            SystemWindow* const one = table.open(check);
            SystemWindow* const two = table.open(check);
            if (!one || !two) return;
            table.until([] { return false; }, 100ms);
            table.forgets();
            table.probe.hands.points(*two, {40, 30});
            table.probe.hands.presses(*two, MouseButton::left, true), table.probe.hands.presses(*two, MouseButton::left, false);
            const auto pressed = [&](std::size_t window) { return std::ranges::any_of(table.events<PointerEvent>(window), [](const PointerEvent& p) { return p.kind == PointerKind::down; }); };
            check.that(table.until([&] { return pressed(1); }), "the one that was pressed hears of it");
            check.that(!pressed(0), "and the other does not");
        });
        add("window.size", {"resizes"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            table.forgets();
            table.probe.hands.resizes(*window, {410, 260});
            check.that(table.until([&] {
                const auto told = table.events<ResizeEvent>();
                return !told.empty() && std::abs(told.back().size.width - 410) < 1.5f && std::abs(told.back().size.height - 260) < 1.5f;
            }), "it is told");
            const Size size = window->logical_size();
            check.that(std::abs(size.width - 410) < 1.5f && std::abs(size.height - 260) < 1.5f, std::format("and has it: {} by {}", size.width, size.height));
        });
        add("window.state", {"arranges"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            const auto stands = [&](WindowState state) {
                return table.until([&] {
                    return window->state() == state && std::ranges::any_of(table.come[0], [&](const Polled& polled) { return polled.state == state; });
                });
            };
            window->toggle_maximize();
            check.that(stands(WindowState::maximized), "it fills the room there is, and says so");
            table.forgets();
            window->toggle_maximize();
            check.that(stands(WindowState::normal), "and goes back");
        });
        add("window.closes", {"closes"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            table.forgets();
            table.probe.hands.closes(*window);
            check.that(table.until([&] { return !table.events<CloseRequestEvent>().empty(); }), "the application is asked");
            check.that(table.come[0].back().quit, "and it is a wish to end");
            check.that(window->logical_size().width >= 1, "which leaves the window as it is");
        });
        add("frame.whole", {"sees"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            const auto frame = picture(*window, 40);
            window->present(frame);
            check.that(table.shows(*window, frame), "a person sees the frame");
            const auto back = window->read_back();
            check.that(back && std::ranges::equal(back->pixels(), frame.pixels()), "and it is read back as it was");
        }, Level::exact);
        add("frame.rows", {"sees"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            auto frame = picture(*window, 40);
            window->present(frame);
            if (!check.that(table.shows(*window, frame), "the first is seen")) return;
            for (int turn = 1; turn <= 3; ++turn) {
                const std::array<mrender::RowSpan, 2> rows{{{4 * turn, 4 * turn + 3}, {60, 61 + turn}}};
                for (const auto& band : rows)
                    for (int y = band.top; y < band.bottom; ++y) std::ranges::fill(std::span(frame.row(y), static_cast<std::size_t>(frame.width())), mrender::raster::Rgba8{static_cast<std::uint8_t>(70 * turn), 20, 30, 255});
                window->present(frame, rows);
                check.that(table.shows(*window, frame), std::format("the rows of change {} and no others", turn));
            }
        }, Level::exact);
        add("frame.drawn", {"sees"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            auto frame = picture(*window, 40);
            const std::array<mrender::RowSpan, 1> all{{{0, frame.height()}}};
            // Drawn where it is seen from: these rows, blue first. What was there before is not looked at.
            const auto draws = [&](std::span<const mrender::RowSpan> rows, const mrender::Moved& moved = {}) {
                std::optional<SystemWindow::Canvas> canvas;
                if (!table.until([&] { return window->busy() ? false : (canvas = window->canvas(frame.width(), frame.height(), rows, moved), true); }) || !canvas) return false;
                for (const auto& band : canvas->whole ? std::span<const mrender::RowSpan>(all) : rows) {
                    for (int y = band.top; y < band.bottom; ++y) std::copy_n(frame.row(y), frame.width(), canvas->pixels.row(y));
                    mrender::raster::turn_red_and_blue(canvas->pixels, band.top, band.bottom);
                }
                window->present_drawn();
                return true;
            };
            if (!draws(all)) return;    // a window that has no such memory is given its frames
            if (!check.that(table.shows(*window, frame), "a person sees what was drawn there")) return;
            const auto back = window->read_back();
            check.that(back && std::ranges::equal(back->pixels(), frame.pixels()), "and it is read back as it was");
            for (int turn = 1; turn <= 4; ++turn) {
                const std::array<mrender::RowSpan, 2> rows{{{4 * turn, 4 * turn + 3}, {60, 61 + turn}}};
                for (const auto& band : rows)
                    for (int y = band.top; y < band.bottom; ++y) std::ranges::fill(std::span(frame.row(y), static_cast<std::size_t>(frame.width())), mrender::raster::Rgba8{static_cast<std::uint8_t>(60 * turn), 20, 30, 255});
                if (!check.that(draws(rows), "the next is drawn there too")) return;
                check.that(table.shows(*window, frame), std::format("the rows of change {} and no others", turn));
            }
            // Rows that were shown, elsewhere: the window has them, and what came where they were is drawn.
            for (const int down : {-7, 5, 12, -3}) {
                const int              width = frame.width() - 20, top = std::max(0, down) + 8, bottom = 90 + std::min(0, down);
                const mrender::Moved   moved{{10, top, width, bottom - top}, down};
                mrender::move(frame, moved);
                const mrender::RowSpan came = down > 0 ? mrender::RowSpan{8, top} : mrender::RowSpan{bottom, 90};
                for (int y = came.top; y < came.bottom; ++y) std::ranges::fill(std::span(frame.row(y), static_cast<std::size_t>(frame.width())), mrender::raster::Rgba8{20, static_cast<std::uint8_t>(90 + 3 * down), 30, 255});
                if (!check.that(draws({&came, 1}, moved), "the next is drawn there too")) return;
                check.that(table.shows(*window, frame), std::format("the rows taken {} down, and those that came", down));
            }
            // And a frame that is given after them is seen, and one drawn there after that.
            frame = picture(*window, 90);
            window->present(frame);
            check.that(table.shows(*window, frame), "a frame that is given comes after those");
            frame = picture(*window, 120);
            if (draws(all)) check.that(table.shows(*window, frame), "and one that is drawn there after it");
        }, Level::exact);
        add("frame.last", {"sees"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            for (int shade = 0; shade < 20; ++shade) window->present(picture(*window, static_cast<std::uint8_t>(shade)));
            check.that(table.shows(*window, picture(*window, 19)), "the last of twenty at once stays");
        }, Level::exact);
        add("frame.sized", {"sees"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            const auto frame = picture(*window, 40);
            // Drawn for a size the window had not yet, or has no more.
            for (const int by : {90, -40}) window->present(mrender::raster::Surface(frame.width() + by, frame.height() + by));
            window->present(frame);
            check.that(table.shows(*window, frame), "the frame of its size is seen, whatever came before it");
        }, Level::exact);
        add("input.pointer", {"points"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            table.forgets();
            const Hands& hands = table.probe.hands;
            hands.points(*window, {70, 50});
            for (int i = 0; i < 2; ++i) hands.presses(*window, MouseButton::left, true), hands.presses(*window, MouseButton::left, false);
            const auto of = [&](PointerKind kind) {
                auto all = table.events<PointerEvent>();
                std::erase_if(all, [&](const PointerEvent& p) { return p.kind != kind; });
                return all;
            };
            if (!check.that(table.until([&] { return of(PointerKind::up).size() == 2; }), "two presses, and their ends")) return;
            const auto down = of(PointerKind::down);
            check.that(std::abs(down[0].position.x - 70) < 1 && std::abs(down[0].position.y - 50) < 1, std::format("where it is: {} {}", down[0].position.x, down[0].position.y));
            check.that(down[0].button == MouseButton::left && (down[0].buttons & 1) != 0 && down[0].clicks == 1, "the button, held");
            check.that(down[1].clicks == 2, "the second soon after is a double click");
            check.that((of(PointerKind::up)[1].buttons & 1) == 0, "and then it is not");
        });
        add("input.wheel", {"points", "turns"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            table.probe.hands.points(*window, {70, 50});
            table.forgets();
            table.probe.hands.turns(*window, 2);
            const auto turned = [&] {
                float down = 0;
                for (const WheelEvent& wheel : table.events<WheelEvent>()) down += wheel.delta.y;
                return down;
            };
            check.that(table.until([&] { return std::abs(turned() - 80) < 0.5f; }), std::format("two notches down are 80 pixels: {}", turned()));
        });
        add("input.keys", {"strikes"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            table.until([&] { return window->has_keyboard_focus(); }, 2s);
            table.forgets();
            const Hands& hands = table.probe.hands;
            const auto   struck = [&](Key key, Modifiers mods) {
                hands.strikes(*window, key, mods, true), hands.strikes(*window, key, mods, false);
                return table.until([&] {
                    const auto all = table.events<KeyEvent>();
                    return std::ranges::any_of(all, [&](const KeyEvent& k) { return k.kind == KeyKind::down && k.key == key && k.mods == mods; }) &&
                           std::ranges::any_of(all, [&](const KeyEvent& k) { return k.kind == KeyKind::up && k.key == key; });
                });
            };
            check.that(struck(Key::a, {}), "a letter");
            check.that(struck(Key::k, Modifier::ctrl | Modifier::shift), "with what is held");
            check.that(struck(Key::digit1, Modifier::shift), "a digit, though Shift prints another there");
            check.that(struck(Key::left, {}) && struck(Key::f5, {}) && struck(Key::enter, {}), "and one that prints nothing");
        });
        add("input.text", {"writes"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            window->text_input(Rect{10, 10, 1, 16});
            table.until([] { return false; }, 100ms);
            table.forgets();
            table.probe.hands.writes(*window, "\xe4\xbd\xa0好 a");
            const auto text = [&] {
                std::string all;
                for (const TextEvent& each : table.events<TextEvent>()) all += each.text;
                return all;
            };
            check.that(table.until([&] { return text() == "\xe4\xbd\xa0好 a"; }), std::format("it is typed: `{}`", text()));
            window->text_input(std::nullopt);
        });
        // What is on the clipboard, once it has come.
        static constexpr auto copied = [](Table& table) {
            std::optional<std::string> text;
            table.system.read_clipboard([&](std::string given) { text = std::move(given); });
            table.until([&] { return text.has_value(); });
            return text.value_or("(nothing came)");
        };
        add("clipboard.own", {}, [](Check& check, Table& table) {
            if (!table.open(check)) return;
            table.system.set_clipboard("ours, 我们的");
            table.turn();
            check.equal(copied(table), std::string("ours, 我们的"), "what was copied");
        });
        add("clipboard.others", {"others", "points"}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            // A person's act stands behind each (a system may ask for one).
            const auto acts = [&] {
                table.forgets();
                table.probe.hands.points(*window, {20, 20});
                table.probe.hands.presses(*window, MouseButton::left, true), table.probe.hands.presses(*window, MouseButton::left, false);
                table.until([&] { return std::ranges::any_of(table.events<PointerEvent>(), [](const PointerEvent& p) { return p.kind == PointerKind::up; }); });
            };
            table.probe.hands.copies("theirs");
            table.until([] { return false; }, 200ms);
            acts();
            check.equal(copied(table), std::string("theirs"), "what another program copied");
            table.system.set_clipboard("ours");
            auto pasted = std::async(std::launch::async, [&] { return table.probe.hands.pastes(); });
            table.until([&] { return pasted.wait_for(0ms) == std::future_status::ready; });
            check.equal(pasted.get(), std::string("ours"), "and the other way");
        });
        add("loop.wakes", {}, [](Check& check, Table& table) {
            SystemWindow* const window = table.open(check);
            if (!window) return;
            table.until([] { return false; }, 200ms);
            std::vector<SystemWindow*> all{window};
            const auto sleeps = [&](std::optional<std::chrono::milliseconds> most) {
                const auto from = Clock::now();
                (void)table.system.poll(all, true, most);
                return Clock::now() - from;
            };
            const auto rested = sleeps(80ms);
            check.that(rested > 40ms && rested < 1s, std::format("by its own time: {}", std::chrono::duration_cast<std::chrono::milliseconds>(rested)));
            std::jthread wakes([&] {
                std::this_thread::sleep_for(60ms);
                table.system.wake();
            });
            const auto woken = sleeps(10s);
            check.that(woken < 2s, std::format("and by another thread: {}", std::chrono::duration_cast<std::chrono::milliseconds>(woken)));
        });
    });
}

}  // namespace omui::host::cts
