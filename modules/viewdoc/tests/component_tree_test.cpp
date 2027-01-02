// Every registered kind's place in the semantic tree: what its nodes say breaks no clause of the specification that one
// node can break (S-1, S-6, S-16 to S-18), as it is made, opened, and switched. Built from the registered types, so a new
// kind is asked too.
import std;
import mlibs.text.harfbuzz;
import omui.viewdoc;
import omui.ui.base;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace vd = omui::viewdoc;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

Value list(std::initializer_list<std::string_view> items) {
    Value::List out;
    for (const std::string_view item : items) out.emplace_back(std::string(item));
    return Value(std::move(out));
}

// What a kind needs to have something to say: its places, its steps, its rows. Each only where the kind has it.
std::vector<std::pair<std::string, Source>> filled(const ComponentType& type) {
    static const std::vector<std::pair<std::string_view, Value>> all{
        {"label", "Subject"},          {"title", "Subject"},        {"text", "Subject"},          {"message", "Saved"},
        {"options", list({"a", "b"})}, {"items", list({"a", "b"})}, {"steps", list({"a", "b"})},  {"tags", list({"a", "b"})},
        {"fields", list({"label"})},   {"model", "sweep"},          {"captions", list({"a", "b"})}, {"terms", list({"a"})},
        {"details", list({"b"})},      {"swatches", list({"#ff0000", "#00ff00"})},                  {"open", true},
    };
    const auto fits = [](spec::PropType wanted, const Value& value) {
        if (wanted == spec::PropType::any) return true;
        return value.list() ? wanted == spec::PropType::string_list : value.type() == Value::Type::boolean ? wanted == spec::PropType::boolean : wanted == spec::PropType::string;
    };
    std::vector<std::pair<std::string, Source>> out;
    if (!type.contract) return out;
    for (const auto& [name, value] : all)
        if (const spec::PropInfo* has = type.contract->prop(name); has && fits(has->type, value)) out.emplace_back(std::string(name), Source{.constant = value});
    return out;
}

std::string broken(Headless& h) {
    std::string out;
    for (const spec::Violation& each : h.tree().violations()) out += std::format("\n  {} {}: {}", each.clause, each.id, each.message);
    return out;
}

}  // namespace

UTest cases{"viewdoc.component-tree", [] {
    register_base_components();

    "every kind says each fact in its place"_test = [] {
        std::size_t kinds = 0, nodes = 0;
        for (const ComponentType* type : registered_types()) {
            if (!type->contract) continue;  // a part another kind makes of itself: asked there
            Headless h(HeadlessOptions{.size = {420, 420}, .fonts = &fonts()});
            (void)h.runtime().model("sweep").push({Row{"docs", Value{}.set("label", "docs").set("parent", "")}, Row{"guide", Value{}.set("label", "guide").set("parent", "docs")}});
            h.mount("main", column({.padding = 24}, {vd::make(type->name, filled(*type), {}, "subject")}));
            h.settle();
            ++kinds;
            expect(broken(h).empty()) << type->name << "as it is made:" << broken(h);
            // Opened and switched, each that offers it: what it holds then is said too.
            for (const std::string_view action : {"expand", "toggle"}) {
                std::vector<std::string> ids;
                for (const spec::SemanticNode& node : h.tree().snapshot({}).nodes)
                    if (node.action(action)) ids.push_back(node.id);
                for (const std::string& id : ids) (void)h.tree().act(id, action, {});
                h.settle();
                expect(broken(h).empty()) << type->name << "after" << action << ':' << broken(h);
            }
            for (const spec::SemanticNode& node : h.tree().snapshot({}).nodes) {
                ++nodes;
                // Both translations have a word for it, and a switch is never without its state.
                const auto attributes = spec::aria_attributes(node);
                const accesskit::Node read = accesskit::describe(node);
                if (spec::roles[static_cast<std::size_t>(node.role)].tells == "checked")
                    expect(read.toggled != accesskit::Toggled::none && std::ranges::any_of(attributes, [](const auto& each) { return each.first == "aria-checked" || each.first == "aria-pressed"; })) << node.id;
            }
        }
        std::println("    {} kinds, {} nodes", kinds, nodes);
        expect(kinds > 40u && nodes > 200u);
    };
}};
