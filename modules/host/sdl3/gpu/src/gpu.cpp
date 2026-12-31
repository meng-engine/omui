module omui.host.sdl3.gpu;

import std;
import mlibs.compose;
import mlibs.rhi;
import mrender.rhi.sdl;
import mrender.vector;
import mlibs.trace;
import omui.host.desktop;

namespace omui::host::sdl3::gpu {

namespace {

mrender::rhi::sdl::Options options_of(const GpuDeviceOptions& asked) {
    mrender::rhi::sdl::Options options;
    options.formats = mrender::gpu_shader_formats();
    options.vulkan_library = asked.vulkan_library;
    options.video_driver = asked.video_driver;
    options.window = static_cast<std::uint32_t>(asked.window.value);
    options.vsync = asked.vsync;
    options.hardware_only = asked.hardware_only;
    return options;
}

struct Making final : GpuMaking {
    Making() = default;
    Making(const Making&) = delete;
    Making& operator=(const Making&) = delete;
    // Not taken: waited for, the renderer let go before its device.
    ~Making() override {
        if (!making_.valid()) return;
        auto device = making_.get();
        renderer_.reset();
    }
    bool ready() const override { return making_.ready(); }
    mlibs::rhi::Result<std::unique_ptr<mlibs::rhi::Device>> get() override { return making_.get(); }
    std::unique_ptr<GpuRenderer> renderer() override { return std::move(renderer_); }
    std::unique_ptr<GpuRenderer> renderer_;  // made on the making thread; read once the making is ready
    mrender::rhi::sdl::Making    making_;    // last: gone first, its thread done before what it writes goes
};

// The device, and its renderer's pipelines beside it on the same thread (a host drawing its first frames with the CPU
// meanwhile takes both over at once): none for a software device an automatic host lets go.
std::unique_ptr<GpuMaking> begin(const GpuDeviceOptions& asked) {
    auto making = std::make_unique<Making>();
    making->making_ = mrender::rhi::sdl::create_async(
        options_of(asked), [into = making.get(), automatic = asked.hardware_only, told = asked.made](mlibs::rhi::Device* device) {
            if (device && !(device->caps().software && automatic)) {
                mlibs::trace::Span span("device.renderer", "rhi");
                if (auto renderer = gpu_renderer(*device)) into->renderer_ = std::move(*renderer);
            }
            if (told) told();
        });
    return making;
}

mlibs::rhi::Result<std::unique_ptr<mlibs::rhi::Device>> create(const GpuDeviceOptions& asked) { return mrender::rhi::sdl::create(options_of(asked)); }

mlibs::rhi::Result<void> claim(mlibs::rhi::Device& device, mlibs::rhi::Target window, bool vsync) { return mrender::rhi::sdl::claim(device, static_cast<std::uint32_t>(window.value), vsync); }
void release(mlibs::rhi::Device& device) { mrender::rhi::sdl::release(device); }

struct Ending final : GpuEnding {
    explicit Ending(mrender::rhi::sdl::Ending ending) : ending_(std::move(ending)) {}
    bool done() const override { return ending_.done(); }
    std::size_t finish() override { return ending_.finish(); }
    mrender::rhi::sdl::Ending ending_;
};

std::unique_ptr<GpuEnding> end(std::unique_ptr<mlibs::rhi::Device> device, std::unique_ptr<GpuRenderer> renderer) {
    std::packaged_task<void()> before([gone = std::move(renderer)]() mutable { gone.reset(); });
    return std::make_unique<Ending>(mrender::rhi::sdl::end_async(std::move(device), std::move(before)));
}

}  // namespace

// Made when installed, not when the program starts (mlibs.compose: a table initialised at start-up would keep
// the backend and the renderer in a program that never installs them).
const GpuService& service() {
    static const GpuService made{"sdl-gpu", &begin, &create, &claim, &end, &gpu_renderer, &gpu_effects, &release};
    return made;
}
void install() { (void)mlibs::compose::process().install(gpu_slot, service(), service().name); }

}  // namespace omui::host::sdl3::gpu
