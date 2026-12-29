// omui.app:package (package.cppm).
module omui.app;

import std;
import mcpplibs.os;
import mlibs.crypto;
import mlibs.delivery.bundle;
import mlibs.hash;
import mlibs.json;
import mlibs.quote;

namespace omui::app {

namespace os = mcpplibs::os;

namespace {

std::filesystem::path system(const std::filesystem::path& path) { return os::fs::extended(path); }
// `bin/tables`, not `/bin/sh` or `../other`: a path that stays below.
bool stays_below(const std::filesystem::path& path) {
    return !path.is_absolute() && !path.has_root_path() && std::ranges::none_of(path, [](const std::filesystem::path& part) { return part == ".."; });
}
std::string problems_of(const std::filesystem::path& file) {
    const auto read = load_manifest(file);
    return read ? std::string{} : to_text(read.error());
}

}  // namespace

Own own_places() {
    const auto data = os::dirs::data();
    return data ? Own{.applications = *data / "omui" / "applications", .state = *data / "omui" / "state"} : Own{};
}
std::expected<mlibs::crypto::SigningKey, std::string> publisher_key(const std::optional<std::filesystem::path>& file) {
    auto held = mlibs::crypto::key_of(file, {.service = "omui", .account = "publisher"});
    if (!held) return std::unexpected(std::move(held.error()));
    // A publisher's key is kept, or it is none: what it signs is told apart by it.
    if (held->not_kept) return std::unexpected(std::format("no publisher's key: the keyring cannot keep one ({}); name a file with its seed (`--key FILE`)", *held->not_kept));
    return std::move(held->key);
}

std::expected<Packed, std::string> pack(const std::filesystem::path& directory, const mlibs::crypto::SigningKey& key) {
    const auto file = manifest_in(directory);
    if (!file) return std::unexpected(file.error());
    const auto app = load_manifest(*file);
    if (!app) return std::unexpected(to_text(app.error()));
    auto files = mlibs::delivery::files_of(directory);
    if (!files) return std::unexpected(std::move(files.error()));
    const std::size_t count = files->size();
    return Packed{.name = app->name, .version = version_text(app->version), .publisher = key.public_key().hex(),
                  .bytes = mlibs::delivery::write_bundle({.kind = std::string(package_kind), .name = app->name, .version = version_text(app->version), .files = std::move(*files), .publisher = {}}, key),
                  .files = count};
}

std::expected<Offered, std::string> offered(std::string_view bytes) {
    auto bundle = mlibs::delivery::read_bundle(bytes);
    if (!bundle) return std::unexpected(std::move(bundle.error()));
    if (bundle->kind != package_kind || !dotted_name(bundle->name) || !parse_version(bundle->version)) return std::unexpected("it is no application");
    return Offered{.name = std::move(bundle->name), .version = std::move(bundle->version), .publisher = std::move(bundle->publisher), .digest = mlibs::hash::sha256_hex(bytes)};
}

std::filesystem::path Applications::place(std::string_view name, std::string_view version) const { return directory_ / os::fs::from_utf8(name) / os::fs::from_utf8(version); }

// Who changes the applications of a directory does it alone (not held where the volume knows no locks).
static os::fs::lock alone_in(const std::filesystem::path& directory) {
    std::error_code error;
    std::filesystem::create_directories(system(directory), error);
    return os::fs::lock::acquire(directory / ".lock", os::fs::lock::kind::exclusive, true).value_or(os::fs::lock{});
}

std::vector<Installed> Applications::all() const {
    std::vector<Installed> out;
    const auto text = os::fs::read(directory_ / "installed.json");
    const auto read = text ? mlibs::json::Document::parse(*text, "installed.json") : std::unexpected(mlibs::json::Problem{});
    if (!read) return out;
    for (const auto& one : read->root()["apps"].items()) {
        Installed made{.name = one["name"].text().value_or(""), .version = one["version"].text().value_or(""), .publisher = one["publisher"].text().value_or(""), .before = one["before"].text().value_or(""),
                       .enabled = one["enabled"].boolean().value_or(false), .directory = {}};
        // The record is a file anybody may have written: a name is a directory's here, and nothing else.
        if (!dotted_name(made.name) || !parse_version(made.version) || (!made.before.empty() && !parse_version(made.before))) continue;
        made.directory = place(made.name, made.version);
        out.push_back(std::move(made));
    }
    return out;
}
std::optional<Installed> Applications::find(std::string_view name) const {
    auto       every = all();
    const auto found = std::ranges::find(every, name, &Installed::name);
    return found == every.end() ? std::nullopt : std::optional(std::move(*found));
}
std::expected<void, std::string> Applications::record(const std::vector<Installed>& all) const {
    std::string text = R"({"$format":"installed@1","apps":[)";
    for (const Installed& one : all)
        text += std::format(R"({}{{"name":{},"version":{},"publisher":{},"before":{},"enabled":{}}})", &one == all.data() ? "" : ",", mlibs::quote::json(one.name), mlibs::quote::json(one.version),
                            mlibs::quote::json(one.publisher), mlibs::quote::json(one.before), one.enabled);
    std::error_code error;
    std::filesystem::create_directories(system(directory_), error);
    if (const auto written = os::fs::write_atomic(directory_ / "installed.json", text + "]}\n"); !written)
        return std::unexpected(std::format("{}: {}", os::fs::utf8(directory_ / "installed.json"), written.error().message()));
    return {};
}

std::expected<Installed, std::string> Applications::install(std::string_view bytes, const InstallOptions& options) {
    auto bundle = mlibs::delivery::read_bundle(bytes, options.publisher ? std::optional<std::string_view>(*options.publisher) : std::nullopt);
    if (!bundle) return std::unexpected(std::move(bundle.error()));
    if (bundle->kind != package_kind) return std::unexpected(std::format("a bundle of `{}` is no application", bundle->kind));
    // Its name and version are claims until its manifest is read: they are a manifest's name and version, or nothing is made of
    // them (D-455).
    if (!dotted_name(bundle->name) || !parse_version(bundle->version))
        return std::unexpected(std::format("an application's name is words of lowercase letters and digits, its version major.minor.patch: `{}` `{}` are not", bundle->name, bundle->version));
    const auto held = alone_in(directory_);
    auto       every = all();
    const auto known = std::ranges::find(every, bundle->name, &Installed::name);
    const auto to = place(bundle->name, bundle->version);
    std::error_code error;
    if (known != every.end() && known->version == bundle->version && !options.replace)
        return std::unexpected(std::format("`{}` {} is installed: ask to replace it to have this one in its place", bundle->name, bundle->version));
    // One name is one publisher's, until who installs it says otherwise.
    if (known != every.end() && known->publisher != bundle->publisher && !options.publisher)
        return std::unexpected(std::format("`{}` is installed from {}, and this one is signed by {}: name that publisher to have it all the same", bundle->name, known->publisher.empty() ? "nobody known" : known->publisher, bundle->publisher));
    // Beside those installed; hidden, it is none of them yet.
    const auto apart = directory_ / std::format(".{}-{}", bundle->name, bundle->version);
    std::filesystem::remove_all(system(apart), error);
    const auto refuses = [&](std::string why) -> std::expected<Installed, std::string> {
        std::error_code ignored;
        std::filesystem::remove_all(system(apart), ignored);
        return std::unexpected(std::format("`{}` {} is not installed: {}", bundle->name, bundle->version, why));
    };
    if (auto unpacked = mlibs::delivery::unpack(*bundle, apart); !unpacked) return refuses(unpacked.error());
    const auto file = manifest_in(apart);
    if (!file) return refuses("no manifest is in it");
    const auto app = load_manifest(*file);
    if (!app) return refuses(problems_of(*file));
    if (app->name != bundle->name || version_text(app->version) != bundle->version) return refuses(std::format("its manifest is of `{}` {}", app->name, version_text(app->version)));
    if (app->tier == Tier::service) {
        const auto program = os::fs::from_utf8(app->entry);
        if (!stays_below(program)) return refuses(std::format("it names a program outside of its own directory (`{}`)", app->entry));
        // A bundle keeps bytes, not whether they run.
        using std::filesystem::perms;
        for (const auto& each : std::filesystem::recursive_directory_iterator(system(apart / program.parent_path()), error))
            if (each.path().filename() == program.filename()) std::filesystem::permissions(each.path(), perms::owner_exec | perms::group_exec, std::filesystem::perm_options::add, error);
    }
    if (options.check)
        if (const auto checked = options.check(*app, apart); !checked) return refuses(checked.error());

    // Placed: its own directory, below this one and nowhere else.
    const auto home = to.parent_path();
    std::filesystem::create_directories(system(home), error);
    if (std::filesystem::weakly_canonical(system(home), error).parent_path() != std::filesystem::weakly_canonical(system(directory_), error)) return refuses(std::format("{} is no directory of its own", os::fs::utf8(home)));
    // One of this version that is there is laid aside until this one is on record: it is there again where that fails.
    const auto aside = directory_ / std::format(".{}-{}-was", bundle->name, bundle->version);
    std::filesystem::remove_all(system(aside), error);
    const auto fails = [&](std::string why) {
        std::error_code ignored;
        std::filesystem::remove_all(system(to), ignored);
        if (std::filesystem::exists(system(aside), ignored)) std::filesystem::rename(system(aside), system(to), ignored);
        return refuses(std::move(why));
    };
    if (std::filesystem::exists(system(to), error)) {
        std::filesystem::rename(system(to), system(aside), error);
        if (error) return refuses(std::format("{}: {}", os::fs::utf8(to), error.message()));
    }
    std::filesystem::rename(system(apart), system(to), error);
    if (error) return fails(std::format("{}: {}", os::fs::utf8(to), error.message()));
    Installed now{.name = bundle->name, .version = bundle->version, .publisher = bundle->publisher, .before = {}, .enabled = true, .directory = to};
    if (known != every.end()) {
        now.before = known->version == now.version ? known->before : known->version;
        *known = now;
    } else {
        every.push_back(now);
    }
    if (const auto kept = record(every); !kept) return fails(kept.error());
    std::filesystem::remove_all(system(aside), error);
    // Older ones than the one before are not kept.
    for (const auto& each : std::filesystem::directory_iterator(system(home), error))
        if (const auto version = os::fs::utf8(each.path().filename()); version != now.version && version != now.before) std::filesystem::remove_all(each.path(), error);
    return now;
}

std::expected<Installed, std::string> Applications::back(std::string_view name) {
    const auto held = alone_in(directory_);
    auto       every = all();
    const auto found = std::ranges::find(every, name, &Installed::name);
    if (found == every.end()) return std::unexpected(std::format("no application `{}` is installed", name));
    std::error_code error;
    if (found->before.empty() || !std::filesystem::is_directory(system(place(name, found->before)), error)) return std::unexpected(std::format("no version before {} of `{}` is kept", found->version, name));
    std::swap(found->version, found->before);
    found->directory = place(found->name, found->version);
    const Installed now = *found;
    if (const auto kept = record(every); !kept) return std::unexpected(kept.error());
    return now;
}
std::expected<Installed, std::string> Applications::enable(std::string_view name, bool enabled) {
    const auto held = alone_in(directory_);
    auto       every = all();
    const auto found = std::ranges::find(every, name, &Installed::name);
    if (found == every.end()) return std::unexpected(std::format("no application `{}` is installed", name));
    found->enabled = enabled;
    const Installed now = *found;
    if (const auto kept = record(every); !kept) return std::unexpected(kept.error());
    return now;
}
std::expected<void, std::string> Applications::remove(std::string_view name) {
    const auto held = alone_in(directory_);
    auto       every = all();
    if (std::erase_if(every, [&](const Installed& one) { return one.name == name; }) == 0) return std::unexpected(std::format("no application `{}` is installed", name));
    if (const auto kept = record(every); !kept) return kept;
    std::error_code error;
    std::filesystem::remove_all(system(directory_ / os::fs::from_utf8(name)), error);
    return error ? std::expected<void, std::string>(std::unexpected(error.message())) : std::expected<void, std::string>{};
}

}  // namespace omui::app
