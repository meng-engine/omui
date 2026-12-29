// omui.lang.ts:view_source — a view document's pointers followed through its builders, and its values as code (view_source.cppm).
module omui.lang.ts;

import std;
import mlibs.json;
import mlibs.quote;
import mlibs.ts;

namespace omui::lang::ts::view_source {

namespace {

namespace source = mlibs::ts::source;
using mlibs::json::Node;
using source::Code;
constexpr std::size_t none = std::string_view::npos;
constexpr std::string_view module_name = "openmui";

bool names_a_module(std::string_view word) { return word.size() == module_name.size() + 2 && word.substr(1, module_name.size()) == module_name; }

// What a module takes from "openmui": each name with the one it has here, and what the whole is called.
struct Taken {
    std::map<std::string, std::string, std::less<>> names;  // here → there
    std::string all;                                        // `import * as ui`
    std::size_t open = none, close = none;                  // the braces of the import that lists them
};
Taken taken(const Code& code) {
    Taken out;
    for (std::size_t at = 0; at + 2 < code.size(); ++at) {
        if (!code.is(at, "import")) continue;
        if (code.is(at + 1, "{") && code.partner(at + 1) != none) {
            const std::size_t close = code.partner(at + 1);
            if (!code.is(close + 1, "from") || close + 2 >= code.size() || !names_a_module(code.word(close + 2))) continue;
            out.open = at + 1, out.close = close;
            for (const auto& [first, last] : code.items(at + 1))
                out.names.emplace(last >= first + 2 && code.is(first + 1, "as") ? code.word(first + 2) : code.word(first), code.word(first));
        } else if (code.is(at + 1, "*") && code.is(at + 2, "as") && at + 5 < code.size() && code.is(at + 4, "from") && names_a_module(code.word(at + 5))) {
            out.all = code.word(at + 3);
        }
    }
    return out;
}

std::string event_property(std::string_view event) {
    std::string name = camel_case(event);
    if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') name[0] = static_cast<char>(name[0] - 'a' + 'A');
    return "on" + name;
}

// A module's text with what follows a pointer of the document's through it.
struct Reader {
    std::string_view text;
    Code code;
    Taken from;

    static std::expected<Reader, std::string> of(std::string_view text) {
        auto code = Code::of(text);
        if (!code) return std::unexpected(code.error());
        Taken from = taken(*code);
        return Reader{text, std::move(*code), std::move(from)};
    }

    // What is called at a pointer of the source's: the builder's own name, and its call's arguments. None: no builder is.
    struct Called {
        std::string name;
        std::vector<std::pair<std::size_t, std::size_t>> arguments;  // first and last tokens
        std::size_t open = none;
    };
    std::optional<Called> called(std::string_view at) const {
        const auto place = source::place(text, at);
        if (!place) return std::nullopt;
        std::size_t token = code.at(place->begin);
        std::string name(code.word(token));
        if (!from.all.empty() && name == from.all && code.is(token + 1, ".")) token += 2, name = code.word(token);
        else if (const auto known = from.names.find(name); known != from.names.end()) name = known->second;
        else return std::nullopt;
        if (!code.is(token + 1, "(")) return std::nullopt;
        return Called{std::move(name), code.items(token + 1), token + 1};
    }
    bool starts(const Called& call, std::size_t argument, std::string_view word) const { return argument < call.arguments.size() && code.is(call.arguments[argument].first, word); }

    // The constant that declares a signal — `const open = given("open", false)` — and whether it is given.
    struct Declared {
        std::string constant;
        bool given = false;
    };
    std::optional<Declared> signal(std::string_view name) const {
        for (std::size_t at = 0; at + 4 < code.size(); ++at) {
            const bool given = code.is(at, "given");
            if ((!given && !code.is(at, "signal")) || !code.is(at + 1, "(")) continue;
            const auto arguments = code.items(at + 1);
            const std::size_t named = given ? 0 : 1;
            if (named >= arguments.size()) continue;
            const std::string_view word = code.word(arguments[named].first);
            if (word.size() < 2 || word.substr(1, word.size() - 2) != name) continue;
            const std::size_t callee = at >= 2 && code.is(at - 1, ".") ? at - 2 : at;
            if (callee >= 2 && code.is(callee - 1, "=")) return Declared{std::string(code.word(callee - 2)), given};
        }
        return std::nullopt;
    }

    std::string computed(std::string_view at, std::string_view pointer) const {
        const auto place = source::place(text, at);
        if (!place) return std::format("`{}`: {}", pointer, place.error());
        std::string excerpt(text.substr(place->begin, std::min<std::size_t>(place->end - place->begin, 48)));
        std::ranges::replace(excerpt, '\n', ' ');
        return std::format("`{}` is what the code at {}:{} makes (`{}`): change it there", pointer, place->line, place->column, excerpt);
    }
};

using Tokens = std::span<const std::string>;

// Of an element, a `when`, an `each`: which argument holds its children.
std::size_t children_of(const Reader& in, const Reader::Called& call) { return !call.arguments.empty() && !in.starts(call, 0, "{") ? 0 : 1; }

std::expected<std::string, std::string> value(const Reader& in, std::string at, Tokens rest);

// Into a list of nodes, or the one that stands in its place.
std::expected<std::string, std::string> node(const Reader& in, std::string at, Tokens rest, std::string_view pointer);
std::expected<std::string, std::string> nodes(const Reader& in, const Reader::Called& call, std::string at, std::size_t argument, Tokens rest, std::string_view pointer) {
    at += std::format("/({}", argument);
    if (rest.empty()) return at;
    if (argument < call.arguments.size() && !in.starts(call, argument, "[")) {
        if (rest[0] != "0") return std::unexpected(std::format("`{}` leads nowhere written", pointer));
    } else {
        at += "/" + rest[0];
    }
    return node(in, std::move(at), rest.subspan(1), pointer);
}

// What an event does: one of them, or a list.
std::expected<std::string, std::string> operation(const Reader& in, std::string at, Tokens rest, std::string_view pointer) {
    if (rest.empty()) return at;
    if (const auto written = source::written_at(in.text, at); written && written->starts_with("[")) at += "/" + rest[0];
    else if (rest[0] != "0") return std::unexpected(std::format("`{}` leads nowhere written", pointer));
    if (rest.size() == 1) return at;
    if (!in.called(at)) return std::unexpected(in.computed(at, pointer));
    if (rest[1] == "verb" || rest[1] == "set" || rest[1] == "emit") return at + "/(0";
    if (rest[1] == "expr" || rest[1] == "value") return at + "/(1";
    if (rest[1] == "args") return at + "/(1" + (rest.size() > 2 ? "/" + mlibs::json::escape(rest[2]) : "");
    return std::unexpected(std::format("`{}` leads nowhere written", pointer));
}

// A property's value, and what of a binding is asked for: a message's key or argument where a call says it.
std::expected<std::string, std::string> value(const Reader& in, std::string at, Tokens rest) {
    if (rest.empty()) return at;
    const auto call = in.called(at);
    if (rest[0] == "expr") return at;  // the call that makes it, `expr("…")` or another: what it gives is the text
    if (rest[0] == "tr") return call && call->name == "tr" ? at + "/(0" : at;
    if (rest[0] == "args" && rest.size() > 1) return at + "/(1/" + mlibs::json::escape(rest[1]);
    if (rest[0] == "signal" || rest[0] == "bind" || rest[0] == "value") return at;
    for (const std::string& each : rest) at += "/" + mlibs::json::escape(each);  // inside of a constant
    return at;
}

std::expected<std::string, std::string> node(const Reader& in, std::string at, Tokens rest, std::string_view pointer) {
    if (rest.empty()) return at;
    const auto call = in.called(at);
    if (!call) return std::unexpected(in.computed(at, pointer));
    const std::string& asked = rest[0];
    if (call->name == "slot") {
        if (asked == "slot") return at + "/(0";
    } else if (call->name == "when") {
        if (asked == "if") return at + "/(0";
        if (asked == "then") return nodes(in, *call, std::move(at), 1, rest.subspan(1), pointer);
        if (asked == "else") return nodes(in, *call, std::move(at), 2, rest.subspan(1), pointer);
    } else if (call->name == "each") {
        if (asked == "in") return at + "/(0";
        if (asked == "where") return at + "/(2";
        if (asked == "body") return rest.size() < 2 ? std::expected<std::string, std::string>(at + "/(1/=>") : node(in, at + "/(1/=>", rest.subspan(2), pointer);
        if (asked == "for") return std::unexpected(std::format("`{}`: a row's name is the parameter of its function: change the code there", pointer));
    } else {
        const std::string properties = at + "/(0";
        if ((asked == "id" || asked == "animate" || asked == "props" || asked == "on") && (call->arguments.empty() || children_of(in, *call) == 0)) return std::unexpected(std::format("`{}` leads nowhere written", pointer));
        if (asked == "children") return nodes(in, *call, std::move(at), children_of(in, *call), rest.subspan(1), pointer);
        if (asked == "id" || asked == "animate") return properties + "/" + asked;
        if (asked == "type") return at + "/()";
        if (asked == "props") return rest.size() < 2 ? std::expected<std::string, std::string>(properties) : value(in, properties + "/" + camel_case(rest[1]), rest.subspan(2));
        if (asked == "on") return rest.size() < 2 ? std::expected<std::string, std::string>(properties) : operation(in, properties + "/" + event_property(rest[1]), rest.subspan(2), pointer);
    }
    return std::unexpected(std::format("`{}` leads nowhere written", pointer));
}

// ── values as code ──

struct Writer {
    const Reader& in;

    std::expected<std::string, std::string> signal(std::string_view name) const {
        if (const auto known = in.signal(name)) return known->constant;
        const std::string quoted = mlibs::quote::json(name);
        return std::unexpected(std::format("the module has no signal {0}: const {1} = given({0}, …)", quoted, name));
    }
    std::string expression(std::string_view text) const {
        if (const auto known = in.signal(text)) return known->constant;
        // A text alone is that text: 'find' is "find".
        if (text.size() >= 2 && (text.front() == '\'' || text.front() == '"') && text.find(text.front(), 1) == text.size() - 1 && !text.contains('\\')) return mlibs::quote::json(text.substr(1, text.size() - 2));
        return std::format("expr({})", mlibs::quote::json(text));
    }
    static std::string key(std::string_view name) {
        const bool bare = !name.empty() && !(name[0] >= '0' && name[0] <= '9') && std::ranges::all_of(name, [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '$'; });
        return bare ? std::string(name) : mlibs::quote::json(name);
    }
    static std::string constant(const Node& value) {
        std::string out;
        if (value.is_object()) {
            for (const auto& [name, member] : value.members()) out += std::format("{}{}: {}", out.empty() ? "" : ", ", key(name), constant(member));
            return out.empty() ? "{}" : std::format("{{ {} }}", out);
        }
        if (value.is_array()) {
            for (const Node& each : value.items()) out += (out.empty() ? "" : ", ") + constant(each);
            return std::format("[{}]", out);
        }
        return value.dump();
    }
    std::string arguments(const Node& given) const {
        std::string out;
        for (const auto& [name, value] : given.members()) out += std::format("{}{}: {}", out.empty() ? "" : ", ", key(name), value.is_string() ? expression(*value.text()) : constant(value));
        return std::format("{{ {} }}", out);
    }
    std::expected<std::string, std::string> property(const Node& value) const {
        if (value.is_object()) {
            if (const auto text = value["expr"].text()) return expression(*text);
            for (const std::string_view which : {"signal", "bind"})
                if (const auto name = value[which].text()) return signal(*name);
            if (const auto key = value["tr"].text())
                return value["args"].size() > 0 ? std::format("tr({}, {})", mlibs::quote::json(*key), arguments(value["args"])) : std::format("tr({})", mlibs::quote::json(*key));
            if (const Node held = value["value"]; held && value.size() == 1) return constant(held);
        }
        return constant(value);
    }
    // A signal's declaration, by what the document says of it.
    static std::string declaration(std::string_view name, const Node& one) {
        const std::string type = one["type"].text().value_or("any"), quoted = mlibs::quote::json(name);
        const std::string_view empty = type == "bool" ? "false" : type == "int" || type == "double" ? "0" : type == "string" ? "\"\"" : type == "list" ? "[]" : type == "map" ? "{}" : "null";
        const Node value = one["value"];
        const std::string held = value ? constant(value) : std::string(empty);
        // What the value does not say of itself.
        const bool said = !value || !value.is_number() || type == (value.is_integer() ? "int" : "double");
        const std::string also = said && type != "double" ? std::string() : std::format(", {}", mlibs::quote::json(type));
        return one["provided"].boolean().value_or(false) ? std::format("given({}, {}{})", quoted, held, also) : std::format("signal({}, {}{})", held, quoted, also);
    }
    std::expected<std::string, std::string> does(const Node& one) const {
        if (const auto target = one["set"].text()) {
            auto name = signal(*target);
            if (!name) return name;
            return std::format("set({}, {})", *name, one["expr"] ? expression(one["expr"].text().value_or("")) : constant(one["value"]));
        }
        const bool verb = static_cast<bool>(one["verb"]);
        const std::string named = mlibs::quote::json((verb ? one["verb"] : one["emit"]).text().value_or(""));
        return one["args"].size() > 0 ? std::format("{}({}, {})", verb ? "run" : "emit", named, arguments(one["args"])) : std::format("{}({})", verb ? "run" : "emit", named);
    }
    std::expected<std::string, std::string> event(const Node& all) const {
        if (!all.is_array()) return does(all);
        std::string out;
        for (const Node& each : all.items()) {
            auto one = does(each);
            if (!one) return one;
            out += (out.empty() ? "" : ", ") + *one;
        }
        return all.size() == 1 ? out : std::format("[{}]", out);
    }
    std::expected<std::string, std::string> list(const Node& all) const {
        if (!all.is_array()) return element(all);
        std::string out;
        for (const Node& each : all.items()) {
            auto one = element(each);
            if (!one) return one;
            out += (out.empty() ? "" : ", ") + *one;
        }
        return std::format("[{}]", out);
    }
    std::expected<std::string, std::string> element(const Node& one) const {
        if (const auto name = one["slot"].text()) return std::format("slot({})", mlibs::quote::json(*name));
        if (const auto condition = one["if"].text()) {
            auto then = list(one["then"]);
            if (!then) return then;
            if (!one["else"]) return std::format("when({}, {})", expression(*condition), *then);
            auto otherwise = list(one["else"]);
            if (!otherwise) return otherwise;
            return std::format("when({}, {}, {})", expression(*condition), *then, *otherwise);
        }
        if (const auto row = one["for"].text()) {
            auto body = element(one["body"].is_array() ? one["body"][std::size_t{0}] : one["body"]);
            if (!body) return body;
            const std::string where = one["where"] ? std::format(", {}", expression(one["where"].text().value_or(""))) : std::string();
            return std::format("each({}, ({}) => {}{})", mlibs::quote::json(one["in"].text().value_or("")), *row, *body, where);
        }
        const auto type = one["type"].text();
        if (!type) return std::unexpected(std::format("this is no element: {}", one.dump()));
        std::string properties;
        const auto put = [&](std::string_view name, std::string_view code) { properties += std::format("{}{}: {}", properties.empty() ? "" : ", ", name, code); };
        if (const auto id = one["id"].text()) put("id", mlibs::quote::json(*id));
        for (const auto& [name, value] : one["props"].members()) {
            auto code = property(value);
            if (!code) return code;
            put(key(camel_case(name)), *code);
        }
        for (const auto& [name, all] : one["on"].members()) {
            auto code = event(all);
            if (!code) return code;
            put(event_property(name), *code);
        }
        if (one["animate"]) put("animate", constant(one["animate"]));
        const std::string callee = camel_case(*type);
        if (one["children"].size() == 0) return std::format("{}({})", callee, properties.empty() ? "{}" : std::format("{{ {} }}", properties));
        auto inside = list(one["children"]);
        if (!inside) return inside;
        return properties.empty() ? std::format("{}({})", callee, *inside) : std::format("{}({{ {} }}, {})", callee, properties, *inside);
    }
};

// What a pointer of the document names, by its last words: a node, a list of them, an event's operations or one, a value.
enum class Kind : std::uint8_t { signal, type, node, nodes, property, event, operation, text, name, constant };
Kind kind_of(Tokens tokens) {
    const std::string& last = tokens.back();
    const std::string_view held = tokens.size() > 1 ? std::string_view(tokens[tokens.size() - 2]) : std::string_view();
    const bool item = !last.empty() && std::ranges::all_of(last, [](char c) { return c >= '0' && c <= '9'; });
    if (tokens.size() == 3 && tokens[1] == "signals") return Kind::signal;
    // From its nearest node on: inside of its properties and events nothing is one.
    std::size_t node = tokens.size();
    for (std::size_t at = tokens.size(); at-- > 0;)
        if (tokens[at] == "root" || (at > 0 && (tokens[at - 1] == "children" || tokens[at - 1] == "then" || tokens[at - 1] == "else" || tokens[at - 1] == "body") && std::isdigit(static_cast<unsigned char>(tokens[at][0])))) {
            node = at;
            break;
        }
    if (node == tokens.size()) return Kind::constant;
    const Tokens inside = tokens.subspan(node + 1);
    if (inside.empty()) return Kind::node;
    if (inside[0] == "type") return Kind::type;
    if (inside[0] == "children" || inside[0] == "then" || inside[0] == "else" || inside[0] == "body") return Kind::nodes;
    if (inside[0] == "if" || inside[0] == "where") return Kind::text;
    if (inside[0] == "props" && inside.size() == 2) return Kind::property;
    if (inside[0] == "props" && inside.size() == 3 && last == "expr") return Kind::text;
    if (inside[0] == "props" && inside.size() == 3 && (last == "signal" || last == "bind")) return Kind::name;
    if (held == "args") return Kind::text;
    if (inside[0] == "on" && inside.size() == 2) return Kind::event;
    if (inside[0] == "on" && inside.size() == 3 && item) return Kind::operation;
    if (inside[0] == "on" && last == "expr") return Kind::text;
    if (inside[0] == "on" && last == "set") return Kind::name;
    return Kind::constant;
}

std::string spliced(std::string_view text, std::size_t from, std::size_t to, std::string_view with) { return std::format("{}{}{}", text.substr(0, from), with, text.substr(to)); }

}  // namespace

bool is(std::string_view text) {
    if (!text.contains(module_name)) return false;
    const auto code = Code::of(text);
    if (!code) return false;
    const Taken from = taken(*code);
    return !from.all.empty() ? std::regex_search(std::string(text), std::regex(from.all + R"(\s*\.\s*view\s*\()"))
                             : std::ranges::any_of(from.names, [](const auto& one) { return one.second == "view"; });
}

std::expected<std::string, std::string> at(std::string_view text, std::string_view pointer) {
    const auto in = Reader::of(text);
    if (!in) return std::unexpected(in.error());
    const auto tokens = mlibs::json::pointer_tokens(pointer).value_or(std::vector<std::string>{});
    if (tokens.size() >= 2 && tokens[0] == "view") {
        if (tokens[1] == "name") return "/(0";
        if (tokens[1] == "root") return node(*in, "/(1", std::span(tokens).subspan(2), pointer);
        if (tokens[1] == "models") return std::unexpected(std::format("`{}`: a model is what an `each` shows: put one in, or take it out", pointer));
        if (tokens[1] == "signals" && tokens.size() > 2) {
            const auto known = in->signal(tokens[2]);
            if (!known) return std::unexpected(std::format("`{}` leads nowhere written", pointer));
            const std::string constant = "/=" + known->constant;
            if (tokens.size() == 3) return constant;
            if (tokens[3] == "type") return constant + "/(2";
            if (tokens[3] == "value" && !known->given) return constant + "/(0";
        }
    }
    return std::unexpected(std::format("`{}` leads nowhere written", pointer));
}

std::string with_room(std::string text, std::string_view pointer) {
    const auto tokens = mlibs::json::pointer_tokens(pointer).value_or(std::vector<std::string>{});
    if (tokens.size() == 3 && tokens[1] == "signals") {
        const auto in = Reader::of(text);
        if (!in || in->signal(tokens[2])) return text;
        // After the last of those there are; else before what is exported.
        std::size_t after = none;
        for (std::size_t at = 0; at + 3 < in->code.size(); ++at)
            if (in->code.is(at, "const") && in->code.is(at + 2, "=") && (in->code.is(at + 3, "given") || in->code.is(at + 3, "signal")))
                if (const auto line = text.find('\n', in->code.token(at).begin); line != std::string::npos) after = line + 1;
        std::string name = camel_case(tokens[2]);
        std::ranges::replace_if(name, [](unsigned char c) { return !std::isalnum(c) && c != '_'; }, '_');
        const std::string declared = std::format("const {} = signal(null, {});\n", name, mlibs::quote::json(tokens[2]));
        if (after == none) after = std::min(text.find("export default"), text.size());
        text.insert(after, declared);
        return text;
    }
    for (std::size_t at_token = tokens.size(); at_token-- > 2;) {
        const std::string& word = tokens[at_token];
        const bool properties = word == "props" || word == "on" || word == "id" || word == "animate";
        if (!properties && word != "children" && word != "then" && word != "else") continue;
        std::string holder;
        for (std::size_t each = 0; each < at_token; ++each) holder += "/" + mlibs::json::escape(tokens[each]);
        const auto in = Reader::of(text);
        const auto of = in ? at(text, holder) : std::unexpected(std::string());
        const auto call = of ? in->called(*of) : std::nullopt;
        if (!call) continue;
        const auto begin_of = [&](std::size_t argument) { return in->code.token(call->arguments[argument].first).begin; };
        const auto end_of = [&](std::size_t argument) { return in->code.token(call->arguments[argument].second).end; };
        const std::size_t close = in->code.token(in->code.partner(call->open)).begin;
        const std::size_t children = children_of(*in, *call);
        if (properties) {
            if (call->arguments.empty()) return spliced(text, close, close, "{}");
            if (children == 0) return spliced(text, begin_of(0), begin_of(0), "{}, ");
            return text;
        }
        const std::size_t argument = word == "children" ? children : word == "then" ? 1 : 2;
        if (argument < call->arguments.size()) return in->starts(*call, argument, "[") ? text : spliced(text, begin_of(argument), end_of(argument), std::format("[{}]", text.substr(begin_of(argument), end_of(argument) - begin_of(argument))));
        return spliced(text, close, close, call->arguments.empty() ? "[]" : ", []");
    }
    return text;
}

std::expected<std::string, std::string> written(std::string_view text, std::string_view pointer, const Node& value) {
    const auto in = Reader::of(text);
    if (!in) return std::unexpected(in.error());
    const Writer writer{*in};
    const auto tokens = mlibs::json::pointer_tokens(pointer).value_or(std::vector<std::string>{});
    if (tokens.empty()) return std::unexpected(std::string("a whole view is its module's text: write it as code"));
    switch (kind_of(tokens)) {
        case Kind::signal: return Writer::declaration(tokens.back(), value);
        case Kind::type: return (in->from.all.empty() ? std::string() : in->from.all + ".") + camel_case(value.text().value_or(""));
        case Kind::node: return writer.element(value);
        case Kind::nodes: return writer.list(value);
        case Kind::property: return writer.property(value);
        case Kind::event: return writer.event(value);
        case Kind::operation: return writer.does(value);
        case Kind::name: return writer.signal(value.text().value_or(""));
        case Kind::text: return value.is_string() ? writer.expression(*value.text()) : Writer::constant(value);
        case Kind::constant: break;
    }
    return Writer::constant(value);
}

std::optional<std::string> with_id(std::string_view code, std::string_view id) {
    constexpr std::string_view before = "export default view(\"x\", ", after = ");";
    const auto changed = source::set(std::format("{}{}{}", before, code, after), "/(1/(0/id", mlibs::quote::json(id));
    if (!changed) return std::nullopt;
    return changed->substr(before.size(), changed->size() - before.size() - after.size());
}

std::string with_imports(std::string text) {
    const auto code = Code::of(text);
    if (!code) return text;
    const Taken from = taken(*code);
    // What is called and is no name of the module's: declared here, a parameter, imported.
    std::set<std::string, std::less<>> known, called;
    for (std::size_t at = 0; at < code->size(); ++at) {
        if (code->token(at).kind != Code::Kind::name) continue;
        const std::string_view word = code->word(at);
        const bool member = at > 0 && code->is(at - 1, ".");
        if (!member && code->is(at + 1, "(") && !(at > 0 && code->is(at - 1, "function"))) called.emplace(word);
        if (at > 0 && (code->is(at - 1, "const") || code->is(at - 1, "let") || code->is(at - 1, "var") || code->is(at - 1, "function") || code->is(at - 1, "class"))) known.emplace(word);
        if (code->is(at, "import") && code->is(at + 1, "{") && code->partner(at + 1) != none)
            for (const auto& [first, last] : code->items(at + 1)) known.emplace(code->word(last));
        // The parameters of an arrow function, one by one and taken apart.
        if (code->is(at + 1, "=") && code->is(at + 2, ">")) known.emplace(word);
    }
    for (std::size_t at = 0; at < code->size(); ++at)
        if (code->is(at, "(") && code->partner(at) != none && code->is(code->partner(at) + 1, "=") && code->is(code->partner(at) + 2, ">"))
            for (std::size_t each = at + 1; each < code->partner(at); ++each)
                if (code->token(each).kind == Code::Kind::name) known.emplace(code->word(each));
    static const std::set<std::string, std::less<>> language{"if", "for", "while", "switch", "return", "typeof", "import", "String", "Number", "Boolean", "Object", "Array", "Math", "JSON", "Symbol", "Map", "Set", "Date", "RegExp", "Error", "parseInt", "parseFloat", "async", "await", "new"};
    std::string missing;
    for (const std::string& name : called)
        if (!known.contains(name) && !language.contains(name) && !from.names.contains(name)) missing += (missing.empty() ? "" : ", ") + name;
    if (missing.empty()) return text;
    if (from.open == none) return std::format("import {{ {} }} from \"{}\";\n{}", missing, module_name, text);
    const auto items = code->items(from.open);
    const std::size_t end = items.empty() ? code->token(from.open).end : code->token(items.back().second).end;
    return spliced(text, end, end, items.empty() ? std::format(" {} ", missing) : std::format(", {}", missing));
}

}  // namespace omui::lang::ts::view_source
