// omui.host.opensal: the window system's slot held by its suite, against osal's own provider with displays in memory and a
// person's hands upon them; and an application upon it, from its view to what a person sees.
import std;
import mcpplibs.mtest;
import meng.agent;
import mlibs.text;
import mlibs.text.harfbuzz;
import omui.agent;
import omui.host.desktop;
import omui.host.desktop.cts;
import omui.host.opensal;
import osal.headless;
import osal.server;
import opensal.surface;
import openhal.link;

using namespace mcpplibs::mtest;
using namespace omui;
using namespace std::chrono_literals;

namespace {

// A person at displays in memory, for one conversation; the next has another.
struct Person {
    std::unique_ptr<osal::Headless> at;
    std::uint32_t                   density = 120;
    std::jthread                    serves;
    std::shared_ptr<openhal::link::End> conversation;
    std::shared_ptr<osal::Readers>      readers = std::make_shared<osal::Readers>();

    std::expected<openhal::link::Provider, std::string> meets() {
        auto ends = openhal::link::End::pair();
        if (!ends) return std::unexpected(ends.error());
        if (serves.joinable()) serves.join();
        at = std::make_unique<osal::Headless>(osal::Headless::Options{.density = density});
        conversation = ends->second;
        serves = std::jthread([end = std::move(ends->second), stage = at->stage(), brings = readers]() mutable { (void)osal::serve(std::move(end), std::move(stage), {.confined = {}, .parts = {}, .readers = std::move(brings)}); });
        return openhal::link::Provider{std::move(ends->first), nullptr};
    }
    // What shows the windows is gone, as one that crashed.
    void ends() { conversation->shut(); }
    // A window by its title, once it is there.
    std::uint32_t number(std::string_view title) const {
        for (int i = 0; i < 500; ++i, std::this_thread::sleep_for(10ms))
            for (const auto& window : at->windows())
                if (window.title == title) return window.surface;
        return 0;
    }
};
Person& person() {
    static Person one;
    return one;
}

host::WindowSystem& system() {
    host::opensal::install();
    host::opensal::shown_by([] { return person().meets(); });
    return *host::window_system();
}

// The person's number of each of the suite's windows.
std::map<const host::SystemWindow*, std::uint32_t>& numbers() {
    static std::map<const host::SystemWindow*, std::uint32_t> all;
    return all;
}
std::uint32_t of(const host::SystemWindow& window) { return numbers()[&window]; }

std::string chord(Key key, Modifiers mods) {
    std::string all;
    if (mods.has(Modifier::ctrl)) all += "Ctrl+";
    if (mods.has(Modifier::alt)) all += "Alt+";
    if (mods.has(Modifier::shift)) all += "Shift+";
    const std::string named(name(key));
    return all + (key >= Key::a && key <= Key::z ? std::string(1, static_cast<char>('a' + (std::to_underlying(key) - std::to_underlying(Key::a)))) : key == Key::digit1 ? "1" : named);
}

mrender::raster::Surface surface_of(const openhal::display::Seen& seen) {
    mrender::raster::Surface out(static_cast<int>(seen.width), static_cast<int>(seen.height));
    std::ranges::transform(seen.pixels, out.pixels().begin(), [](std::uint32_t p) {
        return mrender::raster::Rgba8{static_cast<std::uint8_t>(p >> 16), static_cast<std::uint8_t>(p >> 8), static_cast<std::uint8_t>(p), static_cast<std::uint8_t>(p >> 24)};
    });
    return out;
}

host::cts::Probe hands_at(std::uint32_t density) {
    using host::SystemWindow;
    host::cts::Hands hands{
        .points = [](SystemWindow& w, Point p) { person().at->points(of(w), p.x, p.y); },
        .presses = [](SystemWindow& w, MouseButton b, bool down) { person().at->presses(of(w), b == MouseButton::right ? 0x111 : 0x110, down); },
        .turns = [](SystemWindow& w, int down) { person().at->turns(of(w), 70, 50, 0, down); },
        .strikes = [](SystemWindow& w, Key k, Modifiers m, bool down) { if (down) person().at->strikes(of(w), chord(k, m)); },
        .writes = [](SystemWindow& w, std::string_view text) { person().at->writes(of(w), text); },
        .resizes = [](SystemWindow& w, Size size) { person().at->resizes(of(w), static_cast<std::uint32_t>(size.width), static_cast<std::uint32_t>(size.height)); },
        .closes = [](SystemWindow& w) { person().at->closes(of(w)); },
        .copies = [](std::string_view text) { person().at->copies(text); },
        .pastes = []() -> std::string {
            for (int i = 0; i < 300; ++i, std::this_thread::sleep_for(10ms))
                if (auto text = person().at->pastes(); text && *text != "theirs") return *text;
            return {};
        },
        .sees = [](SystemWindow& w) -> std::optional<mrender::raster::Surface> {
            const auto seen = person().at->sees(of(w));
            return seen && seen->frames ? std::optional(surface_of(*seen)) : std::nullopt;
        }};
    return {.system = [density]() -> host::WindowSystem& { return numbers().clear(), person().density = density, system(); }, .hands = std::move(hands),
            .opened = [](SystemWindow& w) { numbers()[&w] = std::ranges::max(person().at->windows(), {}, &osal::Headless::Window::surface).surface; }};
}

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection all = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return all;
}

}  // namespace

static UTest cases{"host.opensal", [] {
    host::cts::declare(hands_at(120), {.subject = "omui.host.opensal", .required = {"points", "sees", "strikes", "others", "arranges"}});
    host::cts::declare(hands_at(180), {.subject = "omui.host.opensal at 1.5"});

    "an application upon it: what its view draws is what a person sees, and what a person does is told to the view"_test = [] {
        person().density = 120;
        (void)system();
        agent::install();
        DesktopOptions options;
        options.title = "An application";
        options.size = {240, 160};
        options.fonts = &fonts();
        options.app = "opensal-test";
        options.agent = false, options.accessibility = false, options.follow_system = false;
        Desktop desktop(options);
        const auto opened = desktop.open();
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error().text());
        auto colour = signal(std::string("#ff0000"));
        desktop.mount("main", column({.padding = 20}, {box({.id = "swatch", .width = 40, .height = 40, .background = Prop<Fill>(Source{std::nullopt, [colour] { return Value(colour.get()); }, {}})})}));
        const auto number = person().number("An application");
        const auto sees = [&](int x, int y) {
            const auto seen = person().at->sees(number);
            return seen && seen->frames ? seen->pixels[static_cast<std::size_t>(y) * seen->width + static_cast<std::size_t>(x)] : 0u;
        };
        const auto until = [&](auto is_so) {
            for (int i = 0; i < 500 && !is_so(); ++i) (void)desktop.step(false), std::this_thread::sleep_for(5ms);
            return is_so();
        };
        expect(until([&] { return sees(40, 40) == 0xffff0000 && sees(5, 5) == 0xffffffff; })) << std::format("{:x} {:x}", sees(40, 40), sees(5, 5));
        colour.set("#0000ff");
        expect(until([&] { return sees(40, 40) == 0xff0000ff; })) << "and a change of it";
        person().at->resizes(number, 300, 200);
        expect(until([&] { return desktop.runtime().size().width == 300 && sees(290, 190) == 0xffffffff; })) << "of the size a person gave it";
        person().at->closes(number);
        expect(until([&] { return !desktop.step(false); })) << "closed by a person, it ends";
    };

    "what a person does while a frame is on its way is one turn, and the frame after it shows all of it"_test = [] {
        person().density = 120;
        (void)system();
        agent::install();
        DesktopOptions options;
        options.title = "A list";
        options.size = {240, 160};
        options.fonts = &fonts();
        options.app = "opensal-test";
        options.agent = false, options.accessibility = false, options.follow_system = false;
        Desktop desktop(options);
        expect(fatal(desktop.open().has_value()));
        std::vector<Element> rows;
        for (int i = 0; i < 400; ++i) rows.push_back(box({.width = 200, .height = 20, .background = Color::hex(i % 2 ? 0xff336699 : 0xffffffff)}));
        desktop.mount("main", column({}, {scroll({.id = "list", .width = 240, .height = 160}, {column({.id = "rows"}, std::move(rows))})}));
        const auto number = person().number("A list");
        for (int i = 0; i < 40; ++i) (void)desktop.step(false), std::this_thread::sleep_for(2ms);
        const auto        before = desktop.frames_shown();
        std::atomic<bool> done = false;
        std::jthread      turns([&] {    // a wheel that tells of itself a thousand times a second
            for (int i = 0; i < 400; ++i) (void)person().at->turns(number, 70, 50, 0, i % 40 < 20 ? 1 : -1), std::this_thread::sleep_for(1ms);
            done = true;
            (void)person().at->turns(number, 70, 50, 0, 1);
        });
        std::size_t loops = 0;
        while (!done) (void)desktop.step(true), ++loops;
        const auto frames = desktop.frames_shown() - before;
        expect(frames >= 5u && loops <= frames * 2 + 10) << std::format("{} turns of the loop for {} frames", loops, frames);
    };

    "asked to end by the system, a program closes its windows as a person would, and ends in order"_test = [] {
        if constexpr (std::filesystem::path::preferred_separator != '/') return;  // what asks a program to end here is a console's
        else {
            person().density = 120;
            (void)system();
            DesktopOptions options;
            options.title = "It is asked";
            options.size = {200, 120};
            options.fonts = &fonts();
            options.agent = false, options.accessibility = false, options.follow_system = false;
            Desktop desktop(options);
            expect(fatal(desktop.open().has_value()));
            desktop.mount("main", column({}, {text({.text = "a word"})}));
            for (int i = 0; i < 20; ++i) (void)desktop.step(false), std::this_thread::sleep_for(2ms);
            constexpr int terminates = 15;
            expect(std::raise(terminates) == 0);
            bool goes_on = true;
            for (int i = 0; i < 1000 && goes_on; ++i) goes_on = desktop.step(false), std::this_thread::sleep_for(2ms);
            expect(!goes_on);
        }
    };

    "files a person chooses are names and what they hold: nothing says where they lie"_test = [] {
        person().density = 120;
        (void)system();
        const struct Place {
            std::filesystem::path at = std::filesystem::temp_directory_path() / std::format("omui-opensal-files-{}", std::random_device{}());
            ~Place() {
                std::error_code left;
                std::filesystem::remove_all(at, left);
            }
        } place;
        std::filesystem::create_directories(place.at / "inner");
        std::ofstream{place.at / "a.txt"} << "what a holds";
        std::ofstream{place.at / "inner" / "b.txt"} << "what b holds";
        DesktopOptions options;
        options.title = "It asks";
        options.size = {200, 120};
        options.fonts = &fonts();
        options.app = "org.example.asks";
        options.agent = false, options.accessibility = false, options.follow_system = false;
        Desktop desktop(options);
        expect(fatal(desktop.open().has_value()));
        desktop.mount("main", column({}, {text({.text = "a word"})}));
        const auto number = person().number("It asks");
        using Choice = Runtime::FileChoice;
        using Files = std::vector<Runtime::ChosenFile>;
        std::vector<std::string> endings;
        std::filesystem::path    gives;
        person().at->displays().chooses([&](const openhal::display::Pick& pick) {
            endings = pick.endings;
            return gives.empty() ? std::vector<std::filesystem::path>{} : std::vector{gives};
        });
        // It is asked with a person's act; the answer comes while the application goes on.
        const auto asks = [&](Choice choice) -> std::optional<Files> {
            std::optional<Files> answer;
            person().at->clicks(number, 10, 10);
            for (int i = 0; i < 20; ++i) (void)desktop.step(false), std::this_thread::sleep_for(2ms);
            if (!desktop.runtime().native_surfaces().choose_files(choice, [&](Files files) { answer = std::move(files); })) return std::nullopt;
            for (int i = 0; i < 1000 && !answer; ++i) (void)desktop.step(false), std::this_thread::sleep_for(2ms);
            return answer;
        };
        gives = place.at / "a.txt";
        const auto file = asks({.title = "Which?", .filters = {{.name = "Texts", .pattern = "txt;md"}}});
        expect(fatal(file && file->size() == 1));
        expect(file->front().name() == "a.txt" && file->front().path().empty() && file->front().read() == "what a holds");
        expect(endings == std::vector<std::string>{"txt", "md"});
        gives = place.at;
        const auto directory = asks({.kind = Choice::Kind::folder});
        expect(fatal(directory && directory->size() == 1));
        const auto within = directory->front().entries();
        expect(fatal(within && within->size() == 2)) << (within ? "" : within.error());
        expect((*within)[0].name() == "a.txt" && (*within)[0].read() == "what a holds" && !(*within)[0].entries());
        const auto inner = (*within)[1].entries();
        expect(fatal(inner && inner->size() == 1)) << (inner ? "" : inner.error());
        expect(inner->front().read() == "what b holds");
        gives = place.at / "new.txt";
        const auto saved = asks({.kind = Choice::Kind::save, .name = "new.txt"});
        expect(fatal(saved && saved->size() == 1));
        expect(saved->front().write("saved").has_value() && (std::ostringstream{} << std::ifstream{gives}.rdbuf()).str() == "saved");
        gives.clear();
        const auto none = asks({});
        expect(none && none->empty()) << "one who chooses nothing has said so";
        // Dropped on the window without being asked for: an event names them, and the runtime has them by those names.
        std::vector<std::string> names;
        desktop.mount("main", column({}, {painter({.id = "takes", .width = 200, .height = 120, .on_event = [&](EventContext&, const InputEvent& e) {
                                              if (const auto* drop = std::get_if<FileDropEvent>(&e); drop && drop->kind == FileDropEvent::Kind::drop) names = drop->files;
                                              return true;
                                          }})}));
        for (int i = 0; i < 5; ++i) (void)desktop.step(false);
        person().at->drops(number, 30, 30, {place.at / "a.txt", place.at / "inner"});
        for (int i = 0; i < 1000 && names.empty(); ++i) (void)desktop.step(false), std::this_thread::sleep_for(2ms);
        expect(fatal(names.size() == 2));
        expect(names[0].ends_with("/a.txt") && !names[0].contains(place.at.filename().string())) << names[0];
        const auto dropped = desktop.runtime().given_file(names[0]);
        expect(dropped && dropped->read() == "what a holds");
        const auto inside = desktop.runtime().given_file(names[1]);
        expect(inside && inside->entries().transform([](const auto& all) { return all.size(); }) == 1u);
        expect(!desktop.runtime().given_file("given:99/a.txt")) << "what was not given is not there";
    };

    "who may read the program is brought to it: what it means, as far as they may go, in their own name"_test = [] {
        person().density = 120;
        (void)system();
        agent::install();
        DesktopOptions options;
        options.title = "It is read";
        options.size = {200, 120};
        options.fonts = &fonts();
        options.app = "opensal-read";
        options.accessibility = false, options.follow_system = false;
        const auto directory = std::filesystem::temp_directory_path() / std::format("omui-opensal-read-{}", std::random_device{}());
        options.agent_directory = directory;
        Desktop desktop(options);
        expect(fatal(desktop.open().has_value()));
        desktop.mount("main", column({}, {text({.text = "a word"})}));
        const auto until = [&](auto is_so) {
            for (int i = 0; i < 1000 && !is_so(); ++i) (void)desktop.step(false), std::this_thread::sleep_for(5ms);
            return is_so();
        };
        expect(fatal(until([&] { return person().readers->speaks().protocol == "openmui.tree@0.1"; })));
        auto brought = person().readers->bring("agent:ada", opensal::surface::May::read);
        expect(fatal(brought.has_value())) << (brought ? "" : brought.error());
        // Asked as whoever passes requests on asks (meng.agent's Exchange): each answer is known by its number.
        meng::agent::Exchange exchange;
        std::string           heard;
        const auto            asks = [&](std::string_view request) {
            heard.clear();
            std::atomic<bool> done = false;
            const auto        line = exchange.ask(request, [&](std::string_view record, bool last) { heard += std::string(record) + "\n", done = last; });
            expect(fatal(line.has_value())) << (line ? "" : line.error());
            (void)(*brought)->send(std::as_bytes(std::span(*line)));
            std::jthread hears([&] {
                while (!done)
                    if (const auto part = (*brought)->receive()) exchange.hear({reinterpret_cast<const char*>(part->bytes.data()), part->bytes.size()});
                    else break;
            });
            (void)until([&] { return done.load(); });
            if (!done) (*brought)->shut();
            return done.load();
        };
        expect(asks(R"({"op":"snapshot"})") && heard.contains("a word")) << heard;
        expect(asks(R"({"op":"input","events":[{"type":"text","text":"x"}]})") && heard.contains("refused")) << "more than they may: " << heard;
        expect(asks(R"({"op":"snapshot","actor":"person:kun"})") && heard.contains("agent:ada's")) << "in another's name: " << heard;
        std::error_code error;
        std::filesystem::remove_all(directory, error);
    };

    "a provider that is gone and comes again has the window back, as it was; one that ended the program with a reason has not"_test = [] {
        person().density = 120;
        (void)system();
        DesktopOptions options;
        options.title = "It stays";
        options.size = {200, 120};
        options.fonts = &fonts();
        options.app = "opensal-returns";
        options.agent = false, options.accessibility = false, options.follow_system = false;
        Desktop desktop(options);
        expect(fatal(desktop.open().has_value()));
        desktop.mount("main", column({.padding = 0}, {box({.id = "all", .width = 200, .height = 120, .background = "#ff0000"})}));
        const auto seen = [&] {
            for (const auto& window : person().at->windows())
                if (window.title == "It stays")
                    if (const auto picture = person().at->sees(window.surface); picture && picture->frames) return picture->pixels.front() == 0xffff0000;
            return false;
        };
        const auto until = [&](auto is_so, int most = 1000) {
            for (int i = 0; i < most && !is_so(); ++i) (void)desktop.step(false), std::this_thread::sleep_for(5ms);
            return is_so();
        };
        expect(fatal(until(seen)));
        const auto root = desktop.runtime().root();
        person().ends();
        expect(until(seen)) << "the window is there again, with its picture";
        expect(desktop.runtime().root() == root && desktop.step(false)) << "and the program is the one it was";
    };

    "what one window's work changes in another is shown at once, whichever was opened first, though nothing else comes"_test = [] {
        person().density = 120;
        (void)system();
        DesktopOptions options;
        options.title = "The first";
        options.size = {200, 120};
        options.fonts = &fonts();
        options.app = "opensal-two";
        options.agent = false, options.accessibility = false, options.follow_system = false;
        Desktop desktop(options);
        expect(fatal(desktop.open().has_value()));
        const auto other = desktop.open_window({.name = "other", .title = "The other", .size = {200, 120}});
        expect(fatal(other.has_value())) << (other ? "" : other.error().text());
        const std::array runtimes{&desktop.runtime(), &(*other)->runtime()};
        const std::array colours{signal(std::string("#ff0000")), signal(std::string("#ff0000"))};
        for (std::size_t at = 0; at < 2; ++at)
            runtimes[at]->mount("main", column({.padding = 0}, {box({.id = "all", .width = 200, .height = 120, .background = Prop<Fill>(Source{std::nullopt, [colour = colours[at]] { return Value(colour.get()); }, {}})})}));
        const auto shows = [&](std::string_view title, std::uint32_t pixel) {
            for (const auto& window : person().at->windows())
                if (window.title == title)
                    if (const auto picture = person().at->sees(window.surface); picture && picture->frames) return picture->pixels.front() == pixel;
            return false;
        };
        for (int i = 0; i < 1000 && !(shows("The first", 0xffff0000) && shows("The other", 0xffff0000)); ++i) (void)desktop.step(false), std::this_thread::sleep_for(5ms);
        expect(fatal(shows("The first", 0xffff0000) && shows("The other", 0xffff0000)));
        // At rest, each is given work that changes the other; the loop has nothing else to wake for.
        std::array<bool, 2> seen{};
        std::jthread        asks([&] {
            for (std::size_t at = 0; at < 2; ++at) {
                std::this_thread::sleep_for(500ms);
                runtimes[1 - at]->queue().post([&, at] { colours[at].set("#0000ff"); });
                desktop.wake();
                for (int i = 0; i < 200 && !seen[at]; ++i) std::this_thread::sleep_for(5ms), seen[at] = shows(at ? "The other" : "The first", 0xff0000ff);
            }
            desktop.runtime().queue().post([&] { desktop.quit(); });
            desktop.wake();
        });
        while (desktop.step(true)) {}
        asks.join();
        expect(seen[0]) << "the first, by the other's work";
        expect(seen[1]) << "the other, by the first's";
    };
}};
