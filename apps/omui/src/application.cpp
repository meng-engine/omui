// omui app … (commands.cppm): applications that say themselves what they are (`app@1`, omui.app), handed on as one signed
// file and installed for this person; and which of them `omui run` and `omui dev` mean.
module omui.cli;

import std;
import mcpplibs.os;
import meng.agent;
import omui.app;
import omui.core;

namespace omui::cli {

namespace {

namespace os = mcpplibs::os;

Value said_of(const app::Installed& one) {
    Value out = Value{}.set("name", one.name).set("version", one.version).set("publisher", one.publisher).set("at", os::fs::utf8(one.directory));
    if (!one.before.empty()) out.set("before", one.before);
    return out;
}
app::Applications installed() { return app::Applications(app::own_places().applications); }

}  // namespace

std::expected<std::filesystem::path, std::string> described_application(const std::optional<std::string>& named) {
    std::error_code error;
    if (!named) {
        if (std::filesystem::exists("mcpp.toml", error)) return std::filesystem::path{};
        const auto here = app::manifest_in(".");
        return here ? *here : std::filesystem::path{};
    }
    if (app::dotted_name(*named))
        if (const auto one = installed().find(*named)) return one->directory;
    const auto path = os::fs::from_utf8(*named);
    if (app::is_manifest(path)) return path;
    if (std::filesystem::is_directory(os::fs::extended(path), error)) {
        const auto in = app::manifest_in(path);
        if (!in) return std::unexpected(in.error());
        return *in;
    }
    return std::unexpected(std::format("`{}` is no application installed here (`omui app list`), and no directory with a `<name>.app.xdef.ts`", *named));
}

int application(std::string_view what, const meng::agent::Arguments& a, std::ostream& out, std::ostream& err) {
    const auto refuses = [&](std::string_view why, int code = 1) { return err << std::format("omui app {}: {}\n", what, why), code; };
    const auto file_of = [](const std::string& named) { return os::fs::from_utf8(named); };
    if (what == "pack") {
        const auto key = app::publisher_key(a.value("key").transform(file_of));
        if (!key) return refuses(key.error());
        const auto packed = app::pack(file_of(a.value("dir").value_or(".")), *key);
        if (!packed) return refuses(packed.error());
        const auto to = file_of(a.value("out").value_or(std::format("{}-{}.bundle", packed->name, packed->version)));
        if (const auto written = os::fs::write_atomic(to, packed->bytes); !written) return refuses(std::format("{}: {}", os::fs::utf8(to), written.error().message()));
        out << Value{}.set("file", os::fs::utf8(std::filesystem::absolute(to))).set("name", packed->name).set("version", packed->version).set("publisher", packed->publisher).set("files", static_cast<std::int64_t>(packed->files)).set("bytes", static_cast<std::int64_t>(packed->bytes.size())).json() << '\n';
        return 0;
    }
    if (app::own_places().applications.empty()) return refuses("this system says no place for a person's data");
    if (what == "list") {
        for (const app::Installed& one : installed().all()) out << said_of(one).json() << '\n';
        return 0;
    }
    std::expected<app::Installed, std::string> done;
    if (what == "install") {
        const auto file = file_of(a.value("file").value_or(""));
        const auto bytes = os::fs::read(file);
        if (!bytes) return refuses(std::format("{}: {}", os::fs::utf8(file), bytes.error().message()), 2);
        // It starts, or it is not installed: what it would keep is not kept.
        done = installed().install(*bytes, {.publisher = a.value("publisher"), .replace = a.flag("replace"), .check = [](const app::Manifest&, const std::filesystem::path& directory) {
            return app::Alone::start(directory).transform([](const auto&) {});
        }});
    } else if (what == "back") {
        done = installed().back(a.value("name").value_or(""));
    } else if (what == "remove") {
        const std::string name = a.value("name").value_or("");
        if (const auto gone = installed().remove(name); !gone) return refuses(gone.error());
        out << Value{}.set("removed", name).json() << '\n';
        return 0;
    } else {
        return refuses("is no operation of omui's", 2);
    }
    if (!done) return refuses(done.error());
    out << said_of(*done).json() << '\n';
    return 0;
}

}  // namespace omui::cli
