// omui.host.opensal.gpu: Vulkan by a driver of no platform. The suites of mlibs.rhi and mrender hold through its functions;
// every picture is the one the system's own functions draw on the same card, byte for byte; and a window that is a surface of
// opensal shows what the card drew, after the CPU's first frames. OPENHAL_GPU names the provider; without one these are skipped.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import luban.mvulkan;
import mlibs.compose;
import mlibs.cts;
import mlibs.rhi;
import mlibs.rhi.cts;
import mlibs.text;
import mlibs.text.harfbuzz;
import mrender.cts;
import mrender.rhi.vulkan;
import omui.agent;
import omui.host.desktop;
import omui.host.opensal;
import omui.host.opensal.gpu;
import openhal.link;
import osal.headless;
import osal.server;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
namespace rhi = mlibs::rhi;

namespace {

std::unique_ptr<rhi::Device> card() {
    auto device = omui::host::opensal::gpu::service().create({});
    if (!device) {
        if (!mcpplibs::os::env::get("OPENHAL_GPU")) skip("OPENHAL_GPU names no provider: " + device.error().message);
        expect(fatal(false)) << device.error().message << " " << luban::mvulkan::trouble();
    }
    return std::move(*device);
}

using Pictures = std::map<std::string, std::vector<std::byte>, std::less<>>;
Pictures drawn_by(rhi::Device& device, std::string_view subject) {
    Pictures all;
    mrender::cts::declare(device, {.subject = std::string(subject)}, {.drawn = [&](std::string_view scene, std::span<const std::byte> pixels) {
        all.insert_or_assign(std::string(scene), std::vector(pixels.begin(), pixels.end()));
    }});
    return all;
}

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection all = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return all;
}

// The provider, whose devices take no window while `refuses`: a slot has one provider for a program's life.
bool refuses = false;
const omui::GpuService& service() {
    static const omui::GpuService one = [] {
        omui::GpuService made = omui::host::opensal::gpu::service();
        made.claim = [](rhi::Device& device, rhi::Target window, bool vsync) -> rhi::Result<void> {
            if (refuses) return rhi::fail(rhi::Errc::unsupported, "not this one");
            return omui::host::opensal::gpu::service().claim(device, window, vsync);
        };
        return made;
    }();
    return one;
}

// A person's screen with nobody before it, and this program's windows shown there, drawn by the card.
struct Shown {
    std::unique_ptr<osal::Headless> person = std::make_unique<osal::Headless>(osal::Headless::Options{.density = 120});
    std::jthread                    serves;

    Shown() {
        omui::host::opensal::install();
        omui::host::opensal::shown_by([this]() -> std::expected<openhal::link::Provider, std::string> {
            auto ends = openhal::link::End::pair();
            if (!ends) return std::unexpected(ends.error());
            serves = std::jthread([end = std::move(ends->second), stage = person->stage()]() mutable { (void)osal::serve(std::move(end), std::move(stage)); });
            return openhal::link::Provider{std::move(ends->first), nullptr};
        });
        omui::agent::install();
        auto& composition = mlibs::compose::process();
        if (composition.get(omui::gpu_slot) != &service()) expect(fatal(composition.install(omui::gpu_slot, service(), service().name).has_value()));
        omui::host::opensal::takes_devices(true);
    }
};

// A window the card is insisted on for.
omui::DesktopOptions asked() {
    omui::DesktopOptions options;
    options.title = "A card's";
    options.size = {240, 160};
    options.fonts = &fonts();
    options.app = "opensal-gpu";
    options.agent = false, options.accessibility = false, options.follow_system = false;
    options.renderer = omui::DesktopOptions::Renderer::gpu;
    return options;
}

}  // namespace

static UTest cases{"host.opensal.gpu", [] {
    "the suite of mlibs.rhi holds by a driver of no platform"_test = [] {
        const auto device = card();
        std::println("device: {}", device->caps().device);
        rhi::cts::declare(*device, {.subject = "mvulkan"});
    };

    "every picture is the one the system's own Vulkan draws on the same card, byte for byte"_test = [] {
        const auto device = card();
        const auto pictures = drawn_by(*device, "mvulkan");
        const auto own = mrender::rhi::vulkan::create(mrender::rhi::vulkan::environment_options({.card = device->caps().device}));
        if (!own) return std::println("the system's own Vulkan has not this card here ({}): not compared", own.error().message);
        const auto theirs = drawn_by(**own, "own");
        expect(!pictures.empty() && pictures.size() == theirs.size());
        std::size_t others = 0;
        for (const auto& [scene, pixels] : pictures)
            if (const auto same = theirs.find(scene); same == theirs.end() || same->second != pixels) ++others, std::println("  other: {}", scene);
        std::println("{} pictures of {} compared", pictures.size() - others, pictures.size());
        expect(eq(others, 0u));
    };

    "a window: the CPU's first frames, then the card's, and one of another size"_test = [] {
        using namespace omui;
        (void)card();
        Shown shown;
        auto* const person = shown.person.get();
        const auto options = asked();
        Desktop    desktop(options);
        const auto opened = desktop.open();
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error().text());
        auto colour = signal(std::string("#ff0000"));
        desktop.mount("main", column({.padding = 20}, {box({.id = "swatch", .width = 40, .height = 40, .background = Prop<Fill>(Source{std::nullopt, [colour] { return Value(colour.get()); }, {}})})}));
        const auto number = [&] {
            for (int i = 0; i < 500; ++i, std::this_thread::sleep_for(10ms))
                for (const auto& window : person->windows())
                    if (window.title == "A card's") return window.surface;
            return 0u;
        }();
        const auto sees = [&](int x, int y) {
            const auto seen = person->sees(number);
            return seen && seen->frames ? seen->pixels[static_cast<std::size_t>(y) * seen->width + static_cast<std::size_t>(x)] & 0xffffffu : 1u;
        };
        const auto until = [&](auto is_so) {
            for (int i = 0; i < 1000 && !is_so(); ++i) (void)desktop.step(false), std::this_thread::sleep_for(5ms);
            return is_so();
        };
        expect(until([&] { return sees(40, 40) == 0xff0000; })) << std::format("{:x}", sees(40, 40));
        expect(desktop.gpu()) << "it is the card that draws";
        colour.set("#0000ff");
        expect(until([&] { return sees(40, 40) == 0x0000ff; }));
        person->resizes(number, 300, 200);
        expect(until([&] {
            const auto seen = person->sees(number);
            return seen && seen->width == 300 && sees(290, 190) == 0xffffff && sees(40, 40) == 0x0000ff;
        })) << "of the size a person gave it";
        person->closes(number);
        expect(until([&] { return !desktop.step(false); }));
    };

    "a border of the program's own is clear around: what is behind the window shows there"_test = [] {
        using namespace omui;
        (void)card();
        Shown       shown;
        auto* const person = shown.person.get();
        auto        options = asked();
        options.title = "A clear one";
        options.app = "opensal-gpu-clear";
        options.frame = DesktopOptions::Frame::framework;
        options.transparent_frame = true;
        Desktop    desktop(options);
        const auto opened = desktop.open();
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error().text());
        desktop.mount("main", column({.padding = 20}, {box({.id = "swatch", .width = 40, .height = 40, .background = "#ff0000"})}));    // the corner is bare
        const auto number = [&] {
            for (int i = 0; i < 500; ++i, std::this_thread::sleep_for(10ms))
                for (const auto& window : person->windows())
                    if (window.title == "A clear one") return window.surface;
            return 0u;
        }();
        const auto corner = [&]() -> std::uint32_t {
            const auto seen = person->sees(number);
            return seen && seen->frames && desktop.gpu() ? seen->pixels.front() : 0xffffffffu;
        };
        for (int i = 0; i < 1000 && corner() != 0; ++i) (void)desktop.step(false), std::this_thread::sleep_for(5ms);
        expect(eq(corner(), 0u)) << std::format("{:x}", corner());
        person->closes(number);
        for (int i = 0; i < 1000 && desktop.step(false); ++i) std::this_thread::sleep_for(5ms);
    };

    "a window its device does not take is refused, and what was made for it ends in order"_test = [] {
        using namespace omui;
        (void)card();
        const Shown shown;
        refuses = true;
        Desktop    desktop(asked());
        const auto opened = desktop.open();
        refuses = false;
        expect(!opened && opened.error().text().contains("not this one")) << (opened ? "opened" : opened.error().text());
    };
}};
