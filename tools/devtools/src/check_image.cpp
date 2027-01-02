// One file for every system (an ok image, D-550): example 03 built for openkal beside the native one, unchanged, both
// drawing their first picture without a window, and, asked for, in a window of this system: the native one's by the system's
// own, the image's by whoever shows it (osal and openhal-display, on PATH or as OPENSAL and OPENHAL_DISPLAY name them). The
// pictures are the same to the byte, by one contract of the renderer. Given the file instead of building it, and the picture
// it drew elsewhere, this is the check of one file upon another system.
module omui.devtools.check;

import std;
import mcpplibs.os;
import mlibs.devtools.run;
import omui.devtools.support;

namespace omui::devtools::check {

namespace run = mlibs::devtools::run;

using namespace support;
namespace fs = std::filesystem;

namespace {

constexpr std::string_view package = "omui.example.counter", program = "tally", target = "x86_64-openkal";

// The example built for `target` (this machine where that is empty).
std::expected<fs::path, std::string> built(const fs::path& root, std::string_view target, const std::vector<std::string>& profile_args) {
    std::vector<std::string> args{"-p", std::string(package)};
    if (!target.empty()) args.insert(args.end(), {"--target", std::string(target)});
    args.insert(args.end(), profile_args.begin(), profile_args.end());
    const auto made = run::build(root, std::move(args));
    if (!made) return std::unexpected(made.error());
    const auto found = std::ranges::find_if(*made, [](const run::Artifact& one) { return one.kind == "bin" && one.name == program; });
    if (found == made->end()) return std::unexpected(std::format("mcpp reported no {}", program));
    return found->path;
}

// What it draws first, or what a window of it shows after a few frames.
std::expected<std::string, std::string> drawn(const fs::path& file, bool window, const fs::path& picture) {
    const bool image = file.extension() == ".oke";
    std::vector<std::string> args;
    if (image) args.push_back(mcpplibs::os::fs::utf8(file));
    if (window) args.insert(args.end(), {"--frames", "3"});
    // Both by the CPU, whose picture is the same everywhere: a native program else takes this system's card.
    if (window && !image) args.emplace_back("--cpu");
    else args.emplace_back("--headless");
    args.insert(args.end(), {"--png", mcpplibs::os::fs::utf8(picture)});
    // The native program's windows are its system's own, whoever OPENSAL names.
    const auto done = run::program(file.parent_path(), image ? "okrun" : mcpplibs::os::fs::utf8(file), std::move(args),
                                   {.merged = true, .unset = image ? std::vector<std::string>{} : std::vector<std::string>{"OPENSAL"}, .timeout = std::chrono::seconds{120}});
    if (!done) return std::unexpected(done.error());
    const auto bytes = mcpplibs::os::fs::read(picture);
    if (done->status == 0 && bytes && !bytes->empty()) return *bytes;
    const std::string& said = done->out;
    return std::unexpected(std::format("{}, {}", done->timed_out ? "it did not end" : std::format("it ended with {}", done->status),
                                       said.empty() ? "saying nothing" : said.substr(said.size() > 2000 ? said.size() - 2000 : 0)));
}

}  // namespace

int image(const fs::path& root, const std::vector<std::string>& profile_args, const OneFile& asked) {
    const fs::path work = fs::temp_directory_path() / std::format("omui-image-{}", std::random_device{}());
    std::error_code error;
    fs::create_directories(work, error);
    const Removed removed{work};
    const auto native = built(root, {}, profile_args);
    if (!native) return failed(std::format("example 03 was not built: {}", native.error()));
    const auto image = asked.file.empty() ? built(root, target, profile_args) : std::expected<fs::path, std::string>{fs::absolute(asked.file)};
    if (!image) return failed(std::format("example 03 was not built as an image: {}", image.error()));
    const auto keep = [&](const fs::path& where) {
        fs::create_directories(where, error);
        fs::copy(work, where, fs::copy_options::recursive | fs::copy_options::overwrite_existing, error);
        fs::copy_file(*image, where / image->filename(), fs::copy_options::overwrite_existing, error);
        if (const fs::path fonts = image->parent_path() / "fonts"; fs::exists(fonts, error))
            fs::copy(fonts, where / "fonts", fs::copy_options::recursive | fs::copy_options::overwrite_existing, error);
    };
    // One pair: the native program's picture and the image's.
    const auto alike = [&](std::string_view what, bool window) -> std::optional<std::string> {
        const auto by_native = drawn(*native, window, work / std::format("native-{}.png", what));
        if (!by_native) return std::format("example 03, {}: {}", what, by_native.error());
        const auto by_image = drawn(*image, window, work / std::format("image-{}.png", what));
        if (!by_image) return std::format("example 03 as an image, {}: {}", what, by_image.error());
        if (*by_native != *by_image) return std::format("example 03 as an image draws another picture than the native one, {}", what);
        std::cout << std::format("image: {}, the image draws the native one's picture, {} bytes alike\n", what, by_native->size());
        return std::nullopt;
    };
    auto wrong = alike("headless", false);
    if (!wrong && !asked.expects.empty()) {
        const auto elsewhere = mcpplibs::os::fs::read(asked.expects);
        const auto here = mcpplibs::os::fs::read(work / "image-headless.png");
        if (!elsewhere) wrong = std::format("{} cannot be read", mcpplibs::os::fs::utf8(asked.expects));
        else if (!here || *here != *elsewhere) wrong = "the image draws another picture here than where it was built";
        else std::cout << "image: the picture is the one the same file drew where it was built\n";
    }
    if (!wrong && asked.window) wrong = alike("window", true);
    if (!asked.keep.empty()) keep(asked.keep);
    if (!wrong) return 0;
    const fs::path kept = asked.keep.empty() ? root / "target" / "image" : asked.keep;
    if (asked.keep.empty()) keep(kept);
    return failed(std::format("{}: what was drawn is in {}", *wrong, mcpplibs::os::fs::utf8(kept)));
}

}  // namespace omui::devtools::check
