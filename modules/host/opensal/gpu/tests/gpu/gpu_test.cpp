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
        auto                              person = std::make_unique<osal::Headless>(osal::Headless::Options{.density = 120});
        std::shared_ptr<openhal::link::End> conversation;
        std::jthread                      serves;
        host::opensal::install();
        host::opensal::gpu::install();
        host::opensal::shown_by([&]() -> std::expected<openhal::link::Provider, std::string> {
            auto ends = openhal::link::End::pair();
            if (!ends) return std::unexpected(ends.error());
            conversation = ends->second;
            serves = std::jthread([end = std::move(ends->second), stage = person->stage()]() mutable { (void)osal::serve(std::move(end), std::move(stage)); });
            return openhal::link::Provider{std::move(ends->first), nullptr};
        });
        agent::install();
        DesktopOptions options;
        options.title = "A card's";
        options.size = {240, 160};
        options.fonts = &fonts();
        options.app = "opensal-gpu";
        options.agent = false, options.accessibility = false, options.follow_system = false;
        options.renderer = DesktopOptions::Renderer::gpu;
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
}};
