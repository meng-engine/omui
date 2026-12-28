// A page is given its application by its packer, as the snapshot of its manifest (web/manifest.cpp): none is found by its
// own description there yet.
module omui.entry.player;

import std;
import mcpplibs.os;

namespace omui {

std::filesystem::path described_at(const std::filesystem::path&) { return {}; }
std::expected<std::unique_ptr<Described>, std::string> describe(const std::filesystem::path& file) {
    return std::unexpected(std::format("{}: an application by its own description is run by a program, not yet in a page", mcpplibs::os::fs::generic_utf8(file)));
}

}  // namespace omui
