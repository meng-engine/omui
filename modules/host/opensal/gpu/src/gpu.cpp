module omui.host.opensal.gpu;

import std;
import vulkan;
import luban.mvulkan;
import mlibs.compose;
import mlibs.rhi;
import mlibs.trace;
import mrender.rhi.vulkan;
import omui.host.desktop;
import omui.host.opensal;
import osal.vulkan;

namespace omui::host::opensal::gpu {

namespace {

namespace rhi = mlibs::rhi;
namespace backend = mrender::rhi::vulkan;

rhi::Result<std::unique_ptr<rhi::Device>> made() {
    return backend::create({.functions = reinterpret_cast<backend::Functions>(&luban::mvulkan::get_instance_proc_addr), .shows = true});
}

rhi::Result<void> claim(rhi::Device& device, rhi::Target target, bool vsync) {
    if (!target) return rhi::fail(rhi::Errc::invalid, "a window that is no surface of opensal's");
    const Drawn& drawn = *reinterpret_cast<const Drawn*>(target.value);
    // The surface's pictures are the card's from here on; it goes with the device, after what draws in it.
    const auto window = std::make_shared<osal::vulkan::Window>(drawn.of, drawn.surface, drawn.now);
    return backend::claim(device, {.surface = [window](void* instance) { return std::bit_cast<std::uint64_t>(luban::mvulkan::surface_of(static_cast<vk::Instance::CType>(instance), *window)); },
                                   .size = [window] { const auto size = window->size(); return std::pair{size.width, size.height}; },
                                   .vsync = vsync});
}

rhi::Result<std::unique_ptr<rhi::Device>> create(const GpuDeviceOptions& asked) {
    auto device = made();
    if (device && asked.window)
        if (auto claimed = claim(**device, asked.window, asked.vsync); !claimed) return std::unexpected(claimed.error());
    return device;
}

// The device and its renderer's pipelines on a thread of their own, while the CPU draws the first frames.
struct Making final : GpuMaking {
    explicit Making(std::function<void()> told, bool automatic)
        : made_(std::async(std::launch::async, [this, told = std::move(told), automatic] {
              auto device = made();
              if (device && !((*device)->caps().software && automatic)) {
                  const mlibs::trace::Span span("device.renderer", "rhi");
                  if (auto one = gpu_renderer(**device)) renderer_ = std::move(*one);
              }
              done_ = true;
              if (told) told();
              return device;
          })) {}
    ~Making() override {
        if (!made_.valid()) return;
        const auto device = made_.get();  // not taken: the renderer goes before it
        renderer_.reset();
    }
    bool ready() const override { return done_; }
    rhi::Result<std::unique_ptr<rhi::Device>> get() override { return made_.get(); }
    std::unique_ptr<GpuRenderer> renderer() override { return std::move(renderer_); }

    std::unique_ptr<GpuRenderer> renderer_;
    std::atomic<bool>            done_ = false;
    std::future<rhi::Result<std::unique_ptr<rhi::Device>>> made_;  // last: its thread is done before what it writes goes
};
std::unique_ptr<GpuMaking> begin(const GpuDeviceOptions& asked) { return std::make_unique<Making>(asked.made, asked.hardware_only); }

struct Ending final : GpuEnding {
    Ending(std::unique_ptr<rhi::Device> device, std::unique_ptr<GpuRenderer> renderer)
        : left_(std::async(std::launch::async, [device = std::move(device), renderer = std::move(renderer)]() mutable {
              renderer.reset();
              const std::size_t left = device ? device->live() : 0;
              if (left) (void)device.release();  // kept to the program's end: something of it is still held
              device.reset();
              return left;
          })) {}
    ~Ending() override { (void)finish(); }
    bool done() const override { return !left_.valid() || left_.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
    std::size_t finish() override { return left_.valid() ? count_ = left_.get() : count_; }

    std::future<std::size_t> left_;
    std::size_t              count_ = 0;
};
std::unique_ptr<GpuEnding> end(std::unique_ptr<rhi::Device> device, std::unique_ptr<GpuRenderer> renderer) {
    return std::make_unique<Ending>(std::move(device), std::move(renderer));
}

}  // namespace

const GpuService& service() {
    static const GpuService one{"mvulkan", &begin, &create, &claim, &end, &gpu_renderer, &gpu_effects};
    return one;
}
void install() {
    mlibs::compose::Composition& composition = mlibs::compose::process();
    if (composition.get(gpu_slot) != &service()) (void)composition.install(gpu_slot, service(), service().name);
    takes_devices(true);
}

void install_where_named() {
    if (named()) install();
}

}  // namespace omui::host::opensal::gpu
