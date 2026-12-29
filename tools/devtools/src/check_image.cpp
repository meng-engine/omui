// One file for every system (an ok image, D-550): example 03 built for openkal beside the native one, unchanged, both
// drawing their first picture without a window. The picture is the same to the byte, by one contract of the renderer; what
// a loader of any system runs is the image alone.
module omui.devtools.check;

import std;
import mcpplibs.os;
import mlibs.devtools.run;
import omui.devtools.support;

namespace omui::devtools::check {

namespace run = mlibs::devtools::run;

using namespace support;
namespace fs = std::filesystem;

int image(const fs::path& root, const std::vector<std::string>& profile_args) {
    constexpr std::string_view package = "omui.example.counter", target = "x86_64-openkal";
    const fs::path work = fs::temp_directory_path() / std::format("omui-image-{}", std::random_device{}());
    std::error_code error;
    fs::create_directories(work, error);
    const Removed removed{work};
    // What the program draws first, built for `target` (this machine where that is empty).
    const auto drawn = [&](std::string_view target, const fs::path& picture) -> std::expected<std::string, std::string> {
        std::vector<std::string> args{"run", "-p", std::string(package)};
        if (!target.empty()) args.insert(args.end(), {"--target", std::string(target)});
        args.insert(args.end(), profile_args.begin(), profile_args.end());
        args.insert(args.end(), {"--", "--headless", "--png", mcpplibs::os::fs::utf8(picture)});
        const auto [status, said] = mcpp(root, std::move(args));
        const auto bytes = mcpplibs::os::fs::read(picture);
        if (status != 0 || !bytes || bytes->empty()) return std::unexpected(said.substr(said.size() > 2000 ? said.size() - 2000 : 0));
        return *bytes;
    };
    const auto native = drawn({}, work / "native.png");
    if (!native) return failed(std::format("example 03 drew nothing: {}", native.error()));
    const auto of_image = drawn(target, work / "image.png");
    if (!of_image) return failed(std::format("example 03 as an image drew nothing: {}", of_image.error()));
    if (*native != *of_image) {
        const fs::path kept = root / "target" / "image";
        fs::create_directories(kept, error);
        fs::copy(work, kept, fs::copy_options::overwrite_existing, error);
        return failed(std::format("example 03 as an image draws another picture than the native one: both in {}", mcpplibs::os::fs::utf8(kept)));
    }
    std::cout << std::format("image: example 03 built for {} draws the native one's picture, {} bytes alike\n", target, native->size());
    return 0;
}

}  // namespace omui::devtools::check
