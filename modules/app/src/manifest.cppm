// omui.app:manifest — what an application says of itself, the kind `app@1`: its name and version, what it needs, the most it
// may do, its code and the operations of it, and the places it has views for. One description, whatever it runs in: a
// window of its own on any system, a card in an interface, a designer in a studio, a view of a desktop's. Declared in
// TypeScript and evaluated to its snapshot, which is what is read:
//
//     // notes.app.xdef.ts
//     import { defineApp } from "omui/define";
//     export default defineApp({
//       name: "notes", version: "0.1.0", summary: "Notes, found as you type",
//       entry: "main.ts", catalogs: ["notes.ops.xdef.ts"], effects: ["read", "reversible"],
//       places: {
//         windows: [{ id: "notes", view: "ui/notes.ts", width: 960, height: 620 }],
//         cards: [{ id: "today", view: "ui/today.ts" }],
//       },
//     });
//
// What follows from the rest is not said: whether it is run here or is a program of its own (`entry`), whether it has a
// face (`places`), whom it is for (a product's places are under the product's name). A manifest is read whole and every
// problem said where it is (a JSON pointer, a line and column) with what is expected; a field the kind lacks is a problem
// naming the nearest one.
export module omui.app:manifest;

import std;
export import mlibs.json;  // the problems a reader answers with

export namespace omui::app {

// The places of a program's own: a product's name, whose they are, and what they are called. The others — `windows` and
// `cards` — any program may have.
struct Interface {
    std::string_view                  name;    // "studio@1"
    std::string_view                  of;      // whose, in words
    std::span<const std::string_view> places;
};
inline constexpr std::array<std::string_view, 2> common_places{"cards", "windows"};
inline constexpr std::array<std::string_view, 5> studio_places{"bar", "editors", "exporters", "importers", "widgets"};
inline constexpr std::array<std::string_view, 8> desk_places{"bar", "find", "ground", "heads", "notices", "pointer", "pointer_effects", "views"};
inline constexpr std::array<Interface, 2> interfaces{{{"studio@1", "a program where things are made", studio_places}, {"desk@1", "a desktop", desk_places}}};
// The one of a name; null: none is called so.
[[nodiscard]] const Interface* interface_of(std::string_view name) noexcept;

// What is wrong, and where, as lines: each at its JSON pointer, its line and column in the file, with the fix when there is one.
[[nodiscard]] std::string to_text(const std::vector<mlibs::json::Problem>& problems);

// What an application is, as it follows from what it has: one whose data are a design others read and write; one with a face; a
// tool without.
enum class Role : std::uint8_t { domain, view, service };
// How it runs, as it follows from its `entry`: C++ in the program that has it (`builtin`: said by who made it, never by a
// file); TypeScript in a context of its own; a program of its own.
enum class Tier : std::uint8_t { builtin, script, service };
[[nodiscard]] std::string_view role_name(Role role) noexcept;
[[nodiscard]] std::string_view tier_name(Tier tier) noexcept;

struct Version {
    int major = 0, minor = 0, patch = 0;
    // Written out: GCC 16.1 crashes on a defaulted comparison here once an importer uses it.
    friend constexpr bool operator==(const Version& one, const Version& other) noexcept {
        return one.major == other.major && one.minor == other.minor && one.patch == other.patch;
    }
    friend constexpr bool operator<(const Version& one, const Version& other) noexcept {
        if (one.major != other.major) return one.major < other.major;
        if (one.minor != other.minor) return one.minor < other.minor;
        return one.patch < other.patch;
    }
    friend constexpr bool operator>=(const Version& one, const Version& other) noexcept { return !(one < other); }
};
[[nodiscard]] std::optional<Version> parse_version(std::string_view text);
[[nodiscard]] std::string version_text(const Version& version);
// Whether it is an application's name as a manifest writes one: words of lowercase letters, digits, '-' and '_', a '.'
// between — and so a directory's name, never a path (D-455).
[[nodiscard]] bool dotted_name(std::string_view name);

// Another application one needs (`needs.apps`), and which of its versions: `name@^0.1` (the same major, at least this), `name@0.1.2`
// (that one), `name@*` (any).
struct Requirement {
    std::string name;
    std::string range;  // as written after '@'
    [[nodiscard]] bool admits(const Version& version) const;
};

struct EditorPlace {
    std::string id;
    std::vector<std::string> opens;  // the kinds of data it opens (`timeline`, `animation`, a facet's `design`)
    std::string view;                // its view: a document of the application's, or a registered one (built in)
    // A designer's own interface (D-491): the window's areas while somebody is in it, a node of a layout (`split`, `area`)
    // whose `of: "@"` is what was entered. Empty: a tool of the canvas, entered by nobody.
    std::string layout;
};
struct CardPlace {
    std::string id, view;
};
// A window of its own, on any system.
struct WindowPlace {
    std::string id, view;
    double      width = 960, height = 640;
};
struct WidgetPlace {
    std::string type, view;  // a property type of meng.agent.design@1 it shows instead of the generic one
};
// A view of a desktop's (`places.desk`): `bar` the strip over it, `find` what is looked for and done, `views` a whole page,
// `notices` what is told, `heads` a window's frame, `ground` what the plane lies on, `pointer` the person's pointer (drawn to
// pictures the screen itself moves), `pointer_effects` what follows it, a frame behind.
struct DeskPlace {
    std::string place, id, view;
};
struct Setting {
    std::string name, type;  // a property type of meng.agent.design@1
    std::string value;       // its default, as JSON
};

struct Manifest {
    std::string name;
    std::string summary;  // what it is, a line a person reads
    Version     version;
    Role        role = Role::view;
    Tier        tier = Tier::builtin;
    std::string openmui;  // the specification its scripts and views are written against, "0.5" (`needs.openmui`); empty: any
    std::vector<Requirement> requirements;  // the applications it needs beside it (`needs.apps`)
    // Whose places it has views for besides the common ones: "studio@1", "desk@1".
    std::vector<std::string> interfaces;
    std::string design;                 // the protocol by which what it holds is read and written as a design; empty: it has none
    std::vector<std::string> catalogs;  // its operations' catalogs (<name>.ops.xdef.ts), from its directory
    std::string entry;                  // its code: a module (main.ts), or a program ("bin/tables", or a name on PATH), from its directory
    std::vector<std::string> arguments; // its program's
    std::vector<WindowPlace> windows;
    std::vector<CardPlace>   cards;
    std::vector<EditorPlace> editors;               // a studio's, and what follows
    std::vector<WidgetPlace> widgets;
    std::vector<std::string> importers, exporters;  // formats: "image/png", "font/otf"
    std::string              bar;                   // the bar over a studio's window: its view document
    std::vector<DeskPlace>   desk;                  // a desktop's
    std::vector<Setting>     settings;
    // How its own operations are shown while it is active (`acts`, D-436): a table of acts as JSON, its keys operations of its
    // catalogs or their families (`acts@1`'s entries); empty: none.
    std::string acts;
    // Its words in each language it speaks (`messages`, D-454): a language's tag, and each message by its key below the
    // application's name — `title` of `notes` is `tr('notes.title')` in its views. English has every key.
    std::map<std::string, std::map<std::string, std::string, std::less<>>, std::less<>> messages;
    // Of one among others in a program: when it starts (`starts`) — a kind of data opened, an operation of these names asked
    // (exact, `prefix.*`), a domain a project declares. None of the three: when it is enabled.
    std::vector<std::string> kinds, operations, domains;
    std::vector<std::string> effects;  // the most it does, openas's: read, reversible, irreversible, external
    // Who wrote it, as openas writes an actor (`agent:helper`, `person:ana`); empty: not said. An operation whose effect is
    // beyond what its author may do is refused, saying so (the design 2026-12-20 §13.4, §20 item 15): what an agent wrote
    // does no more than that agent may.
    std::string author;
    // What one call of it may take (`budget: { time: "50ms", memory: "8MB" }`): its script's limits; a program's `memory` is
    // its processes', its `processor` the processor time one run of it may use. Zero: the host's.
    std::chrono::milliseconds time_budget{0}, processor_budget{0};
    std::size_t               memory_budget = 0;

    [[nodiscard]] bool has_face() const noexcept { return !editors.empty() || !cards.empty() || !windows.empty() || !widgets.empty() || !desk.empty() || !bar.empty(); }
};

// What a person who speaks this language ("zh-CN", "zh_CN.UTF-8") calls it: its words' `title`, in English where it has none in
// theirs; else its name.
[[nodiscard]] std::string title_of(const Manifest& app, std::string_view language = {});

inline constexpr std::string_view define_name = "omui/define";
// A manifest's file: `<name>.app.xdef.ts`, or its snapshot, `….app.xdef.json`.
[[nodiscard]] bool is_manifest(const std::filesystem::path& file);
// The one of a directory. Error: it has none, or several.
[[nodiscard]] std::expected<std::filesystem::path, std::string> manifest_in(const std::filesystem::path& directory);
// A manifest from its snapshot (`{"$format":"app@1","app":{…}}`); `file` names it in each problem.
[[nodiscard]] std::expected<Manifest, std::vector<mlibs::json::Problem>> read_manifest(std::string_view snapshot, std::string_view file);
// A manifest from its file.
[[nodiscard]] std::expected<Manifest, std::vector<mlibs::json::Problem>> load_manifest(const std::filesystem::path& file);

}  // namespace omui::app
