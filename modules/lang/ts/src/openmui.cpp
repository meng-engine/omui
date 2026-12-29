// omui.lang.ts:openmui — the module's texts put together, and the builders a file asks for (openmui.cppm).
module omui.lang.ts;

import std;
import mlibs.ts;

namespace omui::lang::ts {

namespace {

namespace source = mlibs::ts::source;

constexpr std::string_view module_name = "openmui", asks_for = "openmui:with/";

bool word(std::string_view text) {
    return !text.empty() && !(text[0] >= '0' && text[0] <= '9') && std::ranges::all_of(text, [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '$'; });
}

// What the module itself exports: the names its text says so of.
const std::set<std::string, std::less<>>& own_names() {
    static const std::set<std::string, std::less<>> names = [] {
        std::set<std::string, std::less<>> out;
        for (const auto line : std::views::split(prelude, '\n')) {
            std::string_view rest(line);
            if (!rest.starts_with("export ")) continue;
            rest.remove_prefix(7);
            for (const std::string_view kind : {"const ", "function ", "class "})
                if (rest.starts_with(kind)) {
                    // One declaration may name several: `export const add = …, sub = …;`
                    rest.remove_prefix(kind.size());
                    out.emplace(rest.substr(0, rest.find_first_of(" =({")));
                    if (kind == "const ")
                        for (std::size_t at = rest.find("), "); at != std::string_view::npos; at = rest.find("), ", at + 1))
                            if (const auto next = rest.substr(at + 3), name = next.substr(0, next.find(' ')); word(name) && next.substr(name.size()).starts_with(" = ")) out.emplace(name);
                }
        }
        return out;
    }();
    return names;
}

bool is_module(std::string_view literal) { return literal.size() == module_name.size() + 2 && literal.substr(1, module_name.size()) == module_name; }

}  // namespace

mlibs::ts::DataOptions view_options(mlibs::ts::DataOptions options) {
    options.modules.push_back({std::string(module_name), openmui_module()});
    options.prepared = with_builders, options.named = builders_module;
    return options;
}

std::string openmui_module() { return std::string(of_a_view) + std::string(prelude); }
std::string openmui_of_a_runtime() { return std::string(of_a_runtime) + std::string(prelude); }

std::string with_builders(std::string code) {
    if (!code.contains(module_name)) return code;
    const auto lexed = source::Code::of_script(code);
    if (!lexed) return code;  // what is wrong with it is the engine's to say
    std::vector<std::pair<std::size_t, std::string>> puts;  // before which byte, what
    for (std::size_t at = 0; at + 2 < lexed->size(); ++at) {
        if (!lexed->is(at, "import")) continue;
        std::set<std::string, std::less<>> asked;
        std::size_t from = at + 1;
        if (lexed->is(from, "{") && lexed->partner(from) != std::string::npos) {
            for (const auto& [first, last] : lexed->items(from)) asked.emplace(lexed->word(first));
            from = lexed->partner(from) + 1;
        } else if (lexed->is(from, "*") && from + 2 < lexed->size() && lexed->is(from + 1, "as")) {
            // import * as ui: what it is asked for is what follows `ui.`.
            const std::string_view all = lexed->word(from + 2);
            for (std::size_t use = from + 3; use + 2 < lexed->size(); ++use)
                if (lexed->is(use, all) && lexed->is(use + 1, ".")) asked.emplace(lexed->word(use + 2));
            from += 3;
        } else {
            continue;
        }
        if (from + 1 >= lexed->size() || !lexed->is(from, "from") || !is_module(lexed->word(from + 1))) continue;
        std::string names;
        for (const std::string& name : asked)
            if (word(name) && !own_names().contains(name)) names += (names.empty() ? "" : ",") + name;
        if (!names.empty()) puts.emplace_back(lexed->token(from + 1).end - 1, ":with/" + names);
    }
    for (const auto& [offset, text] : puts | std::views::reverse) code.insert(offset, text);
    return code;
}

std::optional<std::string> builders_module(std::string_view name) {
    if (!name.starts_with(asks_for)) return std::nullopt;
    std::string out = std::format("export * from \"{0}\";\nimport {{ element }} from \"{0}\";\n", module_name);
    for (const auto part : std::views::split(name.substr(asks_for.size()), ',')) {
        const std::string_view one(part);
        if (!word(one)) return std::nullopt;
        std::string type;
        for (const char c : one) type += c >= 'A' && c <= 'Z' ? std::string{'_', static_cast<char>(c - 'A' + 'a')} : std::string(1, c);
        out += std::format("export const {} = (props, children) => element(\"{}\", props, children);\n", one, type);
    }
    return out;
}

}  // namespace omui::lang::ts
