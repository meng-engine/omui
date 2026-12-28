// omui.app:manifest (manifest.cppm): a manifest read from its snapshot, every problem where it is.
module omui.app;

import std;
import meng.agent;
import mlibs.json.reader;
import mlibs.names;
import mlibs.xdef;
import openas;
import mcpplibs.os;
import :reading;

namespace omui::app {

bool dotted_name(std::string_view name) {
    if (name.empty() || name.front() == '.' || name.back() == '.' || name.contains("..")) return false;
    return std::ranges::all_of(name, [](char letter) { return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '-' || letter == '.' || letter == '_'; });
}

namespace {

constexpr std::array app_fields = std::to_array<std::string_view>(
    {"name", "summary", "version", "author", "needs", "effects", "budget", "entry", "arguments", "catalogs", "design", "places", "messages", "settings", "acts", "starts"});
constexpr std::array places_fields = std::to_array<std::string_view>({"windows", "cards", "studio", "desk"});

using Reading = TextReader;

// The messages of one language, an object of them a level of the key.
void words_in(TextReader& reader, const mlibs::json::Node& at, const std::string& prefix, std::map<std::string, std::string, std::less<>>& out) {
    if (!at.is_object()) return reader.say(at, "a language's words are messages by their keys");
    for (const auto& [key, value] : at.members()) {
        if (value.is_object()) words_in(reader, value, prefix + key + ".", out);
        else if (const auto text = value.text()) out.insert_or_assign(prefix + key, *text);
        else reader.say(value, "a message is a text, or an object of them");
    }
}

// "50ms", "2s"; "8MB", "512KB", "1GB": a budget's amounts.
std::optional<std::chrono::milliseconds> parse_time(std::string_view text) {
    double amount = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), amount);
    if (error != std::errc{} || amount <= 0) return std::nullopt;
    const std::string_view unit(end, static_cast<std::size_t>(text.data() + text.size() - end));
    if (unit == "ms") return std::chrono::milliseconds(static_cast<std::int64_t>(std::ceil(amount)));
    if (unit == "s") return std::chrono::milliseconds(static_cast<std::int64_t>(std::ceil(amount * 1000)));
    return std::nullopt;
}
std::optional<std::size_t> parse_size(std::string_view text) {
    double amount = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), amount);
    if (error != std::errc{} || amount <= 0) return std::nullopt;
    const std::string_view unit(end, static_cast<std::size_t>(text.data() + text.size() - end));
    const double scale = unit == "KB" ? 1024.0 : unit == "MB" ? 1024.0 * 1024 : unit == "GB" ? 1024.0 * 1024 * 1024 : 0;
    if (scale == 0) return std::nullopt;
    return static_cast<std::size_t>(amount * scale);
}

// TypeScript runs here; anything else an entry names is a program.
bool is_script(std::string_view entry) { return entry.ends_with(".ts") || entry.ends_with(".js") || entry.ends_with(".mjs"); }

}  // namespace

std::string to_text(const std::vector<mlibs::json::Problem>& problems) {
    std::string out;
    for (const mlibs::json::Problem& problem : problems)
        out += std::format("{}{}{}: {}{}", out.empty() ? "" : "\n", problem.at.empty() ? "/" : problem.at,
                           problem.line ? std::format(" (line {}, column {})", problem.line, problem.column) : std::string(), problem.message,
                           problem.hint.empty() ? std::string() : std::format(" ({})", problem.hint));
    return out;
}

std::string_view role_name(Role role) noexcept {
    switch (role) {
        case Role::domain: return "domain";
        case Role::view: return "view";
        case Role::service: return "service";
    }
    return "view";
}
std::string_view tier_name(Tier tier) noexcept {
    switch (tier) {
        case Tier::builtin: return "builtin";
        case Tier::script: return "script";
        case Tier::service: return "service";
    }
    return "builtin";
}

std::optional<Version> parse_version(std::string_view text) {
    Version version;
    int* parts[] = {&version.major, &version.minor, &version.patch};
    std::size_t at = 0;
    for (std::size_t index = 0; index < 3; ++index) {
        const auto [end, error] = std::from_chars(text.data() + at, text.data() + text.size(), *parts[index]);
        if (error != std::errc{} || *parts[index] < 0) return std::nullopt;
        at = static_cast<std::size_t>(end - text.data());
        if (index < 2) {
            if (at >= text.size() || text[at] != '.') return std::nullopt;
            ++at;
        }
    }
    return at == text.size() ? std::optional(version) : std::nullopt;
}

std::string version_text(const Version& version) { return std::format("{}.{}.{}", version.major, version.minor, version.patch); }

bool Requirement::admits(const Version& version) const {
    if (range == "*") return true;
    const bool caret = range.starts_with('^');
    std::string wanted(caret ? std::string_view(range).substr(1) : std::string_view(range));
    // `^0.1` is `^0.1.0`.
    if (std::ranges::count(wanted, '.') == 1) wanted += ".0";
    const auto least = parse_version(wanted);
    if (!least) return false;
    if (!caret) return version == *least;
    // The same leftmost nonzero part, and at least this.
    if (least->major != 0) return version.major == least->major && version >= *least;
    return version.major == 0 && version.minor == least->minor && version >= *least;
}

std::expected<Manifest, std::vector<mlibs::json::Problem>> read_manifest(std::string_view snapshot, std::string_view file) {
    auto document = snapshot_of(snapshot, file, "app", "export default defineApp({ … }) from \"omui/define\"");
    if (!document) return std::unexpected(std::move(document.error()));
    Reading reader(*document);
    const auto root = document->root();
    const auto app = root["app"];
    if (!app.is_object()) {
        reader.say(root, "an application's manifest is an object", "defineApp({ name: \"…\", version: \"0.1.0\", entry: \"main.ts\" })");
        return std::unexpected(std::move(reader.problems));
    }
    reader.object(app, app_fields, "an application's manifest");
    Manifest manifest;
    manifest.tier = Tier::script;
    manifest.name = reader.required(app["name"], "its name");
    if (!manifest.name.empty() && !dotted_name(manifest.name))
        reader.say(app["name"], "a name is words of lowercase letters and digits, a '.' between", "\"animation.timeline\"");
    manifest.summary = reader.optional(app["summary"], "what it is, in a line");
    if (manifest.summary.contains('\n') || manifest.summary.size() > 200) reader.say(app["summary"], "what it is, in one line of at most 200 bytes");
    const std::string version = reader.required(app["version"], "its version");
    if (!version.empty()) {
        if (const auto parsed = parse_version(version)) manifest.version = *parsed;
        else reader.say(app["version"], "a version is major.minor.patch", "\"0.1.0\"");
    }
    manifest.author = reader.optional(app["author"], "its author");
    if (!manifest.author.empty() && !openas::parse(manifest.author))
        reader.say(app["author"], "its author is an actor as openas writes one", "\"agent:helper\", \"person:ana\"");

    // What it needs, and the most it does.
    if (const auto needs = app["needs"]) {
        reader.object(needs, {"openmui", "apps"}, "what an application needs", "needs: { openmui: \"0.5\", apps: [\"hanim.documents@^0.1\"] }");
        manifest.openmui = reader.optional(needs["openmui"], "the specification's version");
        if (!manifest.openmui.empty() && !parse_version(manifest.openmui + ".0")) reader.say(needs["openmui"], "the specification's major and minor version", "openmui: \"0.5\"");
        const auto apps = reader.texts(needs["apps"], "the applications it needs");
        for (std::size_t index = 0; index < apps.size(); ++index) {
            const auto at = apps[index].find('@');
            Requirement requirement{.name = apps[index].substr(0, at), .range = at == std::string::npos ? std::string("*") : apps[index].substr(at + 1)};
            const std::string least = requirement.range.starts_with('^') ? requirement.range.substr(1) : requirement.range;
            if (!dotted_name(requirement.name) || !(requirement.range == "*" || parse_version(least) || parse_version(least + ".0")))
                reader.say(needs["apps"][index], "one needed is an application's name and a version range", "\"hanim.design@^0.1\"");
            manifest.requirements.push_back(std::move(requirement));
        }
    }
    manifest.effects = reader.texts(app["effects"], "its effects");
    for (std::size_t index = 0; index < manifest.effects.size(); ++index)
        if (!openas::parse_effect(manifest.effects[index])) reader.say(app["effects"][index], "an effect is openas's: read, reversible, irreversible or external");
    if (const auto budget = app["budget"]) {
        reader.object(budget, {"time", "memory", "processor"}, "a budget", "budget: { time: \"50ms\", memory: \"8MB\" }");
        if (const std::string time = reader.optional(budget["time"], "a call's time"); !time.empty()) {
            if (const auto parsed = parse_time(time)) manifest.time_budget = *parsed;
            else reader.say(budget["time"], "a call's time is a number of ms or s", "\"50ms\"");
        }
        if (const std::string processor = reader.optional(budget["processor"], "its processor time"); !processor.empty()) {
            if (const auto parsed = parse_time(processor)) manifest.processor_budget = *parsed;
            else reader.say(budget["processor"], "its processor time is a number of ms or s", "\"60s\"");
        }
        if (const std::string memory = reader.optional(budget["memory"], "its memory"); !memory.empty()) {
            if (const auto parsed = parse_size(memory)) manifest.memory_budget = *parsed;
            else reader.say(budget["memory"], "its memory is a number of KB, MB or GB", "\"8MB\"");
        }
    }

    // Its code.
    manifest.entry = reader.optional(app["entry"], "its entry");
    if (!manifest.entry.empty() && !is_script(manifest.entry)) manifest.tier = Tier::service;
    manifest.arguments = reader.texts(app["arguments"], "its program's arguments");
    if (manifest.tier != Tier::service && !manifest.arguments.empty()) reader.say(app["arguments"], "arguments are a program's: its `entry` is one");
    manifest.catalogs = reader.texts(app["catalogs"], "its catalogs");
    manifest.design = reader.optional(app["design"], "the design protocol");

    // Where it has views.
    if (const auto places = app["places"]) {
        reader.object(places, places_fields, "an application's places");
        for (const auto& window : places["windows"].items()) {
            reader.object(window, {"id", "view", "width", "height"}, "a window");
            WindowPlace made{.id = reader.required(window["id"], "a window's id"), .view = reader.required(window["view"], "its view")};
            made.width = window["width"].number().value_or(made.width), made.height = window["height"].number().value_or(made.height);
            if (made.width < 1 || made.height < 1 || made.width > 16384 || made.height > 16384) reader.say(window, "a window's `width` and `height` are its first size, in logical pixels");
            manifest.windows.push_back(std::move(made));
        }
        for (const auto& card : places["cards"].items()) {
            reader.object(card, {"id", "view"}, "a card");
            manifest.cards.push_back({.id = reader.required(card["id"], "a card's id"), .view = reader.required(card["view"], "its view")});
        }
        if (const auto studio = places["studio"]) {
            reader.object(studio, studio_places, "an application's places in a studio");
            manifest.interfaces.emplace_back("studio@1");
            for (const auto& editor : studio["editors"].items()) {
                reader.object(editor, {"id", "opens", "view", "layout"}, "an editor");
                manifest.editors.push_back({.id = reader.required(editor["id"], "an editor's id"), .opens = reader.texts(editor["opens"], "the kinds it opens"),
                                            .view = reader.required(editor["view"], "its view"), .layout = editor["layout"] ? editor["layout"].dump() : std::string()});
            }
            for (const auto& widget : studio["widgets"].items()) {
                reader.object(widget, {"type", "view"}, "a widget");
                WidgetPlace made{.type = reader.required(widget["type"], "the type it shows"), .view = reader.required(widget["view"], "its view")};
                if (!made.type.empty() && !meng::agent::parse_value_type(made.type)) reader.say(widget["type"], "a widget shows a property type of meng.agent.design@1");
                manifest.widgets.push_back(std::move(made));
            }
            manifest.bar = reader.optional(studio["bar"], "the bar over the window, a view document");
            manifest.importers = reader.texts(studio["importers"], "the formats it imports");
            manifest.exporters = reader.texts(studio["exporters"], "the formats it exports");
        }
        if (const auto desk = places["desk"]) {
            reader.object(desk, desk_places, "an application's places upon a desktop");
            manifest.interfaces.emplace_back("desk@1");
            for (const std::string_view place : desk_places)
                for (const auto& view : desk[place].items()) {
                    reader.object(view, {"id", "view"}, "a view of a desktop");
                    manifest.desk.push_back({.place = std::string(place), .id = reader.required(view["id"], "its id"), .view = reader.required(view["view"], "its view")});
                }
        }
    }

    if (const auto messages = app["messages"]) {
        for (const auto& [language, words] : messages.members()) words_in(reader, words, {}, manifest.messages[language]);
        if (!messages.is_object() || !messages["en"])
            reader.say(messages, "its words are a table for each language, English among them", "messages: { en: { title: \"Notes\" }, \"zh-Hans\": { title: \"便笺\" } }");
        else
            for (const auto& [language, words] : manifest.messages)
                for (const auto& [key, message] : words)
                    if (!manifest.messages["en"].contains(key)) reader.say(messages[language], std::format("`{}` is in `{}` and not in English, which every reader falls back to", key, language));
    }
    if (const auto settings = app["settings"]) {
        if (!settings.is_object()) reader.say(settings, "its settings are an object: a name each, with its type and default");
        for (const auto& [name, setting] : settings.members()) {
            reader.object(setting, {"type", "default"}, "a setting");
            Setting made{.name = name, .type = reader.required(setting["type"], "a setting's type"), .value = setting["default"] ? setting["default"].dump() : "null"};
            if (!made.type.empty() && !meng::agent::parse_value_type(made.type)) reader.say(setting["type"], "a setting's type is a property type of meng.agent.design@1");
            manifest.settings.push_back(std::move(made));
        }
    }
    if (const auto acts = app["acts"]) {
        if (!acts.is_object()) reader.say(acts, "its acts are a table: an operation of its own, and how it is shown");
        else manifest.acts = acts.dump();
    }
    if (const auto starts = app["starts"]) {
        reader.object(starts, {"kinds", "operations", "domains"}, "when an application starts");
        manifest.kinds = reader.texts(starts["kinds"], "the kinds that start it");
        manifest.operations = reader.texts(starts["operations"], "the operations that start it");
        manifest.domains = reader.texts(starts["domains"], "the domains that start it");
    }

    // What follows from what it has (D-332, D-566).
    manifest.role = !manifest.design.empty() ? Role::domain : manifest.has_face() ? Role::view : Role::service;
    if (manifest.tier == Tier::service && manifest.has_face())
        reader.say(app["places"], "a program of its own has no views here: they are another application's, whose code is a script",
                   "move the places to an application that needs this one (`needs.apps`)");
    if (manifest.entry.empty() && !manifest.has_face()) reader.say(app, "an application has code or views", "entry: \"main.ts\"");
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return manifest;
}

std::string title_of(const Manifest& app, std::string_view language) {
    const auto primary = [](std::string_view tag) {
        std::string out(tag.substr(0, tag.find_first_of("-_.@")));
        std::ranges::transform(out, out.begin(), [](char letter) { return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter; });
        return out;
    };
    const std::string wanted = primary(language);
    const std::string* english = nullptr;
    for (const auto& [tag, words] : app.messages) {
        const auto title = words.find("title");
        if (title == words.end()) continue;
        if (primary(tag) == wanted) return title->second;
        if (tag == "en") english = &title->second;
    }
    return english ? *english : app.name;
}

const Interface* interface_of(std::string_view name) noexcept {
    const auto found = std::ranges::find(interfaces, name, &Interface::name);
    return found == interfaces.end() ? nullptr : &*found;
}

bool is_manifest(const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::utf8(file.filename());
    return name.ends_with(".app.xdef.ts") || name.ends_with(".app.xdef.json");
}
std::expected<std::filesystem::path, std::string> manifest_in(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> found;
    std::error_code                    error;
    for (const auto& file : std::filesystem::directory_iterator(mcpplibs::os::fs::extended(directory), error))
        if (is_manifest(file.path())) found.push_back(directory / file.path().filename());
    if (found.empty()) return std::unexpected(std::format("{}: no application is here: `<name>.app.xdef.ts` says what one is", mcpplibs::os::fs::generic_utf8(directory)));
    // Its declaration and that one's snapshot are one application.
    std::ranges::sort(found, std::ranges::greater{});
    const auto name_of = [](const std::filesystem::path& file) { return mcpplibs::os::fs::utf8(file.filename().replace_extension()); };
    if (std::ranges::any_of(found, [&](const auto& each) { return name_of(each) != name_of(found.front()); }))
        return std::unexpected(std::format("{}: several applications are here, {} and {}: each has a directory of its own", mcpplibs::os::fs::generic_utf8(directory), mcpplibs::os::fs::utf8(found.front().filename()),
                                           mcpplibs::os::fs::utf8(found.back().filename())));
    return found.front();
}
std::expected<Manifest, std::vector<mlibs::json::Problem>> load_manifest(const std::filesystem::path& file) {
    auto snapshot = declared_snapshot(file, "app");
    if (!snapshot) return std::unexpected(std::move(snapshot.error()));
    return read_manifest(*snapshot, mcpplibs::os::fs::generic_utf8(file));
}

}  // namespace omui::app
