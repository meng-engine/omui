// What draws a frame on a device, whichever backend made it: the parts of a GpuService that are the same for all.
module omui.host.desktop;

import std;
import mlibs.rhi;
import mrender.effect;
import mrender.frame;
import mrender.vector;

namespace omui {

namespace {

struct Renderer final : GpuRenderer {
    explicit Renderer(mrender::GpuFrame frame) : frame_(std::move(frame)) {}
    mlibs::rhi::Result<void> render(std::span<const mrender::FrameLayer> layers, mlibs::rhi::Texture target, std::uint32_t width, std::uint32_t height,
                                    const mrender::GpuFrameOptions& options) override {
        auto rendered = frame_.render(layers, target, width, height, options);
        if (!rendered) return std::unexpected(rendered.error());
        return {};
    }
    mrender::GpuFrame frame_;
};

struct Effects final : GpuEffects {
    explicit Effects(mrender::effect::Options options) : library_(std::move(options)) {}
    mrender::effect::Library& library() noexcept override { return library_; }
    std::vector<std::string> load(const std::filesystem::path& directory) override {
        std::vector<std::string> problems;
        if (auto loaded = library_.load_directory(directory); !loaded)
            for (const auto& problem : loaded.error()) problems.push_back(std::format("effect: {}", problem.text()));
        return problems;
    }
    Reloaded reload() override {
        Reloaded out;
        for (const mrender::effect::Reload& one : library_.poll()) {
            if (one.ok()) {
                out.reloaded.push_back(std::format("effect {} reloaded in {} ms", one.name, static_cast<double>(one.took.count()) / 1000.0));
            } else {
                for (const auto& problem : one.problems) out.problems.push_back(std::format("effect {}: {}", one.name, problem.text()));
            }
        }
        return out;
    }
    mrender::effect::Library library_;
};

}  // namespace

mlibs::rhi::Result<std::unique_ptr<GpuRenderer>> gpu_renderer(mlibs::rhi::Device& device) {
    auto frame = mrender::GpuFrame::create(device);
    if (!frame) return std::unexpected(frame.error());
    return std::unique_ptr<GpuRenderer>(std::make_unique<Renderer>(std::move(*frame)));
}

std::unique_ptr<GpuEffects> gpu_effects(const mlibs::rhi::Device* device, std::function<std::expected<std::string, std::string>(const std::filesystem::path&)> data) {
    return std::make_unique<Effects>(
        mrender::effect::Options{.formats = device ? device->caps().formats : mrender::gpu_shader_formats(), .data = std::move(data)});
}

}  // namespace omui
