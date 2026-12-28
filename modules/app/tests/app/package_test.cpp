// An application handed on (omui.app:package): its directory as one signed file, installed by its name with the version before
// kept, gone back to and taken away; one altered, of another publisher, or refused by who installs it changes nothing.
import std;
import omui.app;
import mlibs.crypto;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace app = omui::app;
namespace os = mcpplibs::os;
namespace fs = std::filesystem;

namespace {

fs::path fresh(std::string_view name) {
    const auto      to = temp_dir() / name;
    std::error_code error;
    fs::remove_all(to, error);
    fs::create_directories(to);
    return to;
}
// The example at this version.
fs::path tally(const fs::path& beside, std::string_view version) {
    const auto to = beside / std::format("tally-{}", version);
    fs::copy(fs::path(std::source_location::current().file_name()).parent_path().parent_path().parent_path() / "examples" / "tally", to, fs::copy_options::recursive);
    const auto  file = to / "tally.app.xdef.ts";
    std::string text = os::fs::read(file).value_or("");
    text.replace(text.find(R"("0.1.0")"), 7, std::format("\"{}\"", version));
    (void)os::fs::write_atomic(file, text);
    // What is kept beside its files is not of it.
    fs::create_directories(to / ".history");
    (void)os::fs::write_atomic(to / ".history" / "head", "1");
    return to;
}
mlibs::crypto::SigningKey key(std::uint8_t of) {
    std::array<std::uint8_t, 32> seed{};
    seed.fill(of);
    return std::move(*mlibs::crypto::SigningKey::from_seed(seed));
}

}  // namespace

static UTest cases{"omui.app.package", [] {
    "packed, installed, started, replaced by the next version, gone back to, taken away"_test = [] {
        const auto root = fresh("handed-on");
        const auto mine = key(1);
        const auto first = app::pack(tally(root, "0.1.0"), mine), next = app::pack(tally(root, "0.2.0"), mine), third = app::pack(tally(root, "0.3.0"), mine);
        expect(fatal(first && next && third)) << (first ? "" : first.error());
        expect(first->name == "tally" && first->version == "0.1.0" && first->files == 4u && first->publisher == mine.public_key().hex()) << first->files;
        const auto what = app::offered(first->bytes), other = app::offered(next->bytes);
        expect(what && what->name == "tally" && what->version == "0.1.0" && what->publisher == first->publisher && other && what->digest != other->digest) << "told before it is installed";
        expect(!app::offered("no bundle"));
        app::Applications installed(root / "applications");
        expect(installed.all().empty());
        const auto placed = installed.install(first->bytes);
        expect(fatal(placed.has_value())) << (placed ? "" : placed.error());
        expect(placed->enabled && placed->before.empty() && !fs::exists(placed->directory / ".history"));
        expect(app::Alone::start(placed->directory).has_value()) << "it runs where it is installed";
        expect(!installed.install(first->bytes) && installed.install(first->bytes, {.replace = true}).has_value()) << "the same again is asked for";
        expect(app::Alone::start(installed.find("tally")->directory).has_value() && std::ranges::distance(fs::directory_iterator(root / "applications")) == 2) << "and is there whole, with nothing left beside it";
        const auto newer = installed.install(next->bytes);
        expect(fatal(newer.has_value())) << (newer ? "" : newer.error());
        expect(newer->version == "0.2.0" && newer->before == "0.1.0" && installed.all().size() == 1u);
        const auto was = installed.back("tally");
        expect(was && was->version == "0.1.0" && was->before == "0.2.0" && installed.find("tally")->version == "0.1.0" && fs::exists(was->directory / "main.ts"));
        expect(installed.back("tally")->version == "0.2.0") << "and forth";
        expect(installed.install(third->bytes).has_value() && !fs::exists(root / "applications" / "tally" / "0.1.0") && fs::exists(root / "applications" / "tally" / "0.2.0")) << "the one before alone is kept";
        expect(!installed.enable("tally", false)->enabled && !installed.find("tally")->enabled);
        expect(installed.remove("tally").has_value() && !installed.find("tally") && !fs::exists(root / "applications" / "tally"));
        expect(!installed.back("tally") && !installed.remove("tally"));
    };

    "one altered, by another publisher, or refused by who installs it: nothing is other than it was"_test = [] {
        const auto root = fresh("refused");
        const auto mine = key(1), other = key(2);
        const auto first = app::pack(tally(root, "0.1.0"), mine), theirs = app::pack(tally(root, "0.2.0"), other);
        expect(fatal(first && theirs));
        app::Applications installed(root / "applications");
        std::string altered = first->bytes;
        altered[altered.size() / 2] ^= 1;
        expect(!installed.install(altered) && !installed.install("no bundle") && installed.all().empty());
        const auto unwanted = installed.install(first->bytes, {.publisher = {}, .replace = false, .check = [](const app::Manifest& it, const fs::path& directory) -> std::expected<void, std::string> {
            expect(it.name == "tally" && fs::exists(directory / "main.ts")) << "asked with its files there";
            return std::unexpected("not today");
        }});
        expect(!unwanted && unwanted.error().contains("not today") && installed.all().empty() && std::ranges::distance(fs::directory_iterator(root / "applications")) == 0) << (unwanted ? "" : unwanted.error());
        expect(fatal(installed.install(first->bytes).has_value()));
        const auto another = installed.install(theirs->bytes);
        expect(!another && another.error().contains(other.public_key().hex()) && installed.find("tally")->version == "0.1.0") << (another ? "" : another.error());
        expect(!installed.install(theirs->bytes, {.publisher = mine.public_key().hex()})) << "asked of one publisher, signed by another";
        const auto told = installed.install(theirs->bytes, {.publisher = other.public_key().hex()});
        expect(told && told->publisher == other.public_key().hex()) << (told ? "" : told.error());
    };

    "one that cannot be put on record is not there; the one it was to replace is"_test = [] {
        const auto root = fresh("unrecorded");
        const auto mine = key(1);
        const auto first = app::pack(tally(root, "0.1.0"), mine);
        expect(fatal(first.has_value()));
        app::Applications installed(root / "applications");
        const auto placed = installed.install(first->bytes);
        expect(fatal(placed.has_value()));
        (void)os::fs::write_atomic(placed->directory / "mark", "the one there was");
        // (A directory stands where the record is written.)
        fs::remove(root / "applications" / "installed.json");
        fs::create_directories(root / "applications" / "installed.json" / "kept");
        expect(!installed.install(first->bytes, {.replace = true}) && fs::exists(placed->directory / "mark"));
        fs::remove_all(root / "applications" / "tally");
        expect(!installed.install(first->bytes) && !fs::exists(placed->directory));
    };

    "a record written by another hand names no directory but one of these"_test = [] {
        const auto root = fresh("record");
        fs::create_directories(root / "applications");
        (void)os::fs::write_atomic(root / "applications" / "installed.json", R"({"$format":"installed@1","apps":[{"name":"../tally","version":"0.1.0","enabled":true},{"name":"tally","version":"../../0","enabled":true},{"name":"kept","version":"1.0.0","enabled":true}]})");
        const auto all = app::Applications(root / "applications").all();
        expect(all.size() == 1u && all[0].name == "kept");
    };
}};
