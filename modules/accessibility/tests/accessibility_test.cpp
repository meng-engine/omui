// The tree as assistive technology reads it: what changes say, where nodes and
// a text's lines lie, and the requests a screen reader makes performed as the
// person's input. What a node becomes is the specification's, and tested there
// (spec/conformance/T).
import std;
import mlibs.text.harfbuzz;
import omui.core;
import omui.view;
import omui.semantic;
import omui.accessibility;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace a11y = omui::accessibility;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

RuntimeOptions options() {
    RuntimeOptions o;
    o.fonts = &fonts();
    o.size = {320, 200};
    return o;
}

struct App {
    Signal<int>  count{0};
    Signal<bool> extra{false};

    View view() {
        return column({.padding = 8, .gap = 4}, {
            text({.id = "title", .text = "Notes", .style = "title"}),
            text({.id = "count", .text = derive([c = count] { return std::format("{} notes", c.get()); })}),
            box({.id = "add", .width = 60, .height = 24, .label = "Add note",
                 .on = {{"press", [c = count](const Value&) { c.set(c.peek() + 1); }}}}),
            when([e = extra] { return e.get(); }, [] { return box({.id = "more", .width = 40, .height = 20, .label = "More"}); }),
        });
    }
};

// A text field of two lines ("ab\n", "cd"), each character 10 wide, whose
// selection a test moves: what a text box says of its laid-out text.
struct Field {
    static constexpr std::string_view name = "field";
    static constexpr Role             role = Role::text_box;
    Services*   services = nullptr;
    NodeId      node;
    std::size_t anchor = 0, focus = 0;
    static inline bool joined = false;  // its two lines one, as a very long line is cut

    void mount(Services& s, NodeId n) {
        services = &s;
        node = n;
    }
    void semantics(SemanticsContext&, spec::SemanticNode& n) const {
        n.name = "Note";
        n.value = Value("ab\ncd");
        n.states.set(State::editable).set(State::focusable);
        n.actions.push_back({"set_selection", Effect::read, {}, {}, {{"anchor", "i64"}, {"focus", "i64"}}});
    }
    ActResult act(ActContext& ctx, std::string_view a) {
        if (a != "set_selection") return ActResult::fail("no such action");
        anchor = static_cast<std::size_t>(ctx.args.get("anchor")->as_int());
        focus = static_cast<std::size_t>(ctx.args.get("focus")->as_int());
        return ActResult::done();
    }
    std::optional<TextLayout> text_layout() const {
        TextLayout t;
        t.text = "ab\ncd";
        t.lines.push_back({0, 3, Rect{10, 20, 30, 16}, false, {1, 1, 1}, {0, 10, 20}, {10, 10, 0}});
        t.lines.push_back({3, 5, Rect{10, 36, 20, 16}, false, {1, 1}, {0, 10}, {10, 10}});
        t.lines[0].continues = joined;
        t.anchor = anchor;
        t.focus = focus;
        return t;
    }
};

Element field(std::string id) {
    Element e;
    e.type = &component_type<Field>();
    e.id = std::move(id);
    return e;
}

const accesskit::Node* find(const std::vector<accesskit::Node>& nodes, std::string_view id) {
    for (const accesskit::Node& n : nodes)
        if (n.key == accesskit::key_of(id)) return &n;
    return nullptr;
}

}  // namespace

UTest cases{"accessibility", [] {

    "the mirror: the window, what changed, the focus"_test = [] {
        Runtime rt(options());
        App app;
        rt.mount("main", app.view());
        rt.frame({seconds(0), {}});
        a11y::Mirror mirror(rt, {.name = "Notes window"});
        const auto first = mirror.refresh();
        expect(first.nodes.size() == mirror.size() && mirror.size() >= 4) << std::format("{}", mirror.size());
        const accesskit::Node* root = find(first.nodes, "app");
        expect(root && root->role == "Window" && root->label == "Notes window" && mirror.root() == root->key);
        expect(first.focus == mirror.root()) << "nothing focused: the window";
        const accesskit::Node* add = find(first.nodes, "main/add");
        expect(add && add->label == "Add note" && add->has(accesskit::Action::click));
        expect(mirror.id_of(add->key) == std::optional<std::string>("main/add"));
        expect(mirror.refresh().empty()) << "nothing happened";

        app.count.set(3);
        rt.frame({seconds(0), {}});
        const auto d = mirror.refresh();
        expect(d.nodes.size() == 1 && d.nodes[0].key == accesskit::key_of("main/count") && d.nodes[0].value == "3 notes");

        app.extra.set(true);
        rt.frame({seconds(1), {}});
        const auto added = mirror.refresh();
        expect(find(added.nodes, "main/more") != nullptr) << "the new node";
        bool parent_sent = false;
        for (const accesskit::Node& n : added.nodes)
            parent_sent = parent_sent || std::ranges::find(n.children, accesskit::key_of("main/more")) != n.children.end();
        expect(parent_sent) << "and the node that holds it, with its children";
        app.extra.set(false);
        rt.frame({seconds(2), {}});
        (void)mirror.refresh();
        expect(!mirror.id_of(accesskit::key_of("main/more"))) << "a removed node is forgotten";

        mirror.rename("Renamed");
        bool renamed = false;
        mirror.each([&](const accesskit::Node& n) { renamed = renamed || (n.key == mirror.root() && n.label == "Renamed"); });
        expect(renamed);
    };

    "a screen reader follows the person's focus, not another participant's (D-419)"_test = [] {
        Runtime rt(options());
        App app;
        rt.mount("main", app.view());
        app.extra.set(true);
        (void)rt.frame({});
        rt.set(rt.find("main/more"), "focusable", Value(true));
        (void)rt.frame({});
        a11y::Mirror mirror(rt);
        (void)mirror.refresh();
        const Actor agent{"agent", "ada", {}};
        Invocation call;
        call.actor = agent;
        call.remote = true;
        expect(rt.act(rt.find("main/more"), "focus", call).exit_code() == spec::exit_code::success);
        (void)rt.frame({});
        expect(mirror.refresh().focus == mirror.root()) << "the agent's focus: the person has none";
        rt.focus(rt.find("main/add"));
        (void)rt.frame({});
        expect(mirror.refresh().focus == accesskit::key_of("main/add")) << "the person's";
        rt.focus(rt.find("main/more"));
        (void)rt.frame({});
        expect(mirror.refresh().focus == accesskit::key_of("main/more")) << "moved to what the agent had focused already";
    };

    "a scroll is one node told: each node placed in its parent, a scroll view's content moved back by its offset"_test = [] {
        Runtime rt(options());
        auto y = signal(0.0);
        std::vector<Element> rows;
        for (int i = 0; i < 40; ++i) rows.push_back(box({.id = std::format("r{}", i), .height = 30, .label = std::format("Row {}", i)}));
        rt.mount("main", column({.padding = 10}, {scroll({.id = "view", .y = y, .height = 120}, {column({.id = "list"}, std::move(rows))})}));
        expect(rt.frame({seconds(0), {}}).failure.empty());
        a11y::Mirror mirror(rt);
        const auto first = mirror.refresh();
        const accesskit::Node* view = find(first.nodes, "main/view");
        const accesskit::Node* r5 = find(first.nodes, "main/view/list/r5");
        expect(view && view->scrolled && view->scrolled->y == 0.0f && view->origin && view->origin->y == 10.0f) << "the scroll view: its place, its offset";
        expect(r5 && r5->origin && r5->origin->y == 150.0f && r5->bounds && r5->bounds->y == 0.0f)
            << (r5 && r5->origin ? std::format("r5 at {} in the view's content", r5->origin->y) : std::string("none"));
        y.set(200.0);
        expect(rt.frame({seconds(1), {}}).failure.empty());
        const auto scrolled = mirror.refresh();
        const accesskit::Node* moved = find(scrolled.nodes, "main/view");
        expect(moved && moved->scrolled && moved->scrolled->y == 200.0f) << "its offset, told";
        expect(!find(scrolled.nodes, "main/view/list/r5") && !find(scrolled.nodes, "main/view/list/r10"))
            << "the rows keep their place in its content: not told again";
        expect(scrolled.nodes.size() <= 2) << std::format("{} nodes told", scrolled.nodes.size());
        // A row's place in the window, as AccessKit composes it: the view's place, less its offset, plus the row's.
        const Rect window = rt.screen_bounds(rt.find("main/view/list/r10"));
        float view_y = 0, offset = 0, row_y = -1;
        mirror.each([&](const accesskit::Node& n) {
            if (n.key == accesskit::key_of("main/view") && n.origin && n.scrolled) view_y = n.origin->y, offset = n.scrolled->y;
            if (n.key == accesskit::key_of("main/view/list/r10") && n.origin && n.bounds) row_y = n.origin->y + n.bounds->y;
        });
        expect(std::abs(view_y - offset + row_y - window.y) < 0.01f) << std::format("r10 at {} in the window, told {}", window.y, view_y - offset + row_y);
    };

    "a node that moves is one node told: what it holds keeps its place in it"_test = [] {
        Runtime rt(options());
        auto x = signal(0.0);
        Element card = box({.id = "card", .width = 120, .height = 60, .label = "Card"}, {box({.id = "save", .width = 40, .height = 20, .label = "Save"})});
        card.prop("translate_x", Source(derive([x] { return Value(x.get()); })));
        rt.mount("main", column({}, {std::move(card)}));
        expect(rt.frame({seconds(0), {}}).failure.empty());
        a11y::Mirror mirror(rt);
        (void)mirror.refresh();
        x.set(50.0);
        for (double t = 1; t < 3; t += 0.5) expect(rt.frame({seconds(t), {}}).failure.empty());
        const auto moved = mirror.refresh();
        const accesskit::Node* told = find(moved.nodes, "main/card");
        expect(told && told->origin && told->origin->x > 0) << "the card, at its new place";
        expect(!find(moved.nodes, "main/card/save")) << "its button, where it was in it: not told again";
    };

    "a screen reader's requests, performed as the person's input"_test = [] {
        Runtime rt(options());
        App app;
        rt.mount("main", app.view());
        rt.frame({seconds(0), {}});
        a11y::Mirror mirror(rt);
        (void)mirror.refresh();
        int woken = 0;
        mirror.set_wake([&] { ++woken; });
        // Requests come from the platform's threads, and wait.
        std::jthread at([&] { mirror.queue({.target = accesskit::key_of("main/add"), .action = accesskit::Action::click}); });
        at.join();
        expect(woken == 1 && mirror.waiting() == 1 && app.count.peek() == 0) << "nothing is done off the runtime's thread";
        const auto answers = mirror.serve();
        expect(answers.size() == 1 && answers[0].exit_code() == std::optional<int>(0));
        expect(app.count.peek() == 1 && mirror.waiting() == 0);

        const Envelope none = mirror.perform({.target = 12345, .action = accesskit::Action::click});
        expect(none.exit_code() == std::optional<int>(1));
        const Envelope wrong = mirror.perform({.target = accesskit::key_of("main/add"), .action = accesskit::Action::increment});
        expect(wrong.exit_code() == std::optional<int>(1)) << "an action the node has not is refused, not guessed";
        expect(app.count.peek() == 1);
    };

    "one line cut in runs: each says the next and the one before on its line"_test = [] {
        Field::joined = true;
        Runtime rt(options());
        rt.mount("main", column({}, {field("note")}));
        rt.frame({seconds(0), {}});
        a11y::Mirror mirror(rt);
        const auto first = mirror.refresh();
        Field::joined = false;
        const accesskit::Node* note = find(first.nodes, "main/note");
        expect(note && note->children.size() == 2);
        if (!note || note->children.size() != 2) return;
        const accesskit::Node *a = nullptr, *b = nullptr;
        for (const accesskit::Node& n : first.nodes) {
            if (n.key == note->children[0]) a = &n;
            if (n.key == note->children[1]) b = &n;
        }
        expect(a && b && a->next_on_line == b->key && b->previous_on_line == a->key && !a->previous_on_line && !b->next_on_line) << "the relations both ways";
    };

    "a text field's text: its runs (lines), characters and caret; a screen reader moves the selection"_test = [] {
        Runtime rt(options());
        Signal<int> unused{0};
        rt.mount("main", column({}, {field("note")}));
        rt.frame({seconds(0), {}});
        a11y::Mirror mirror(rt);
        const auto first = mirror.refresh();
        const accesskit::Node* note = find(first.nodes, "main/note");
        expect(note && note->role == "TextInput" && note->children.size() == 2) << "the field holds a run a line";
        if (!note) return;
        std::vector<const accesskit::Node*> runs;
        for (std::uint64_t k : note->children)
            for (const accesskit::Node& n : first.nodes)
                if (n.key == k) runs.push_back(&n);
        expect(runs.size() == 2 && runs[0]->role == "TextRun" && runs[0]->value == "ab\n" && runs[1]->value == "cd") << "each run's words, the line break with the first";
        expect(runs.size() == 2 && runs[0]->lengths == std::vector<std::uint8_t>{1, 1, 1} && runs[1]->positions == std::vector<float>{0, 10});
        expect(note->selection && note->selection->focus.run == note->children[0] && note->selection->focus.index == 0) << "the caret at the start";
        expect(note->has(accesskit::Action::set_text_selection));
        // A screen reader selects "bc" (the second character of the first run to the first of the second… one past it).
        accesskit::Request r{.target = note->key, .action = accesskit::Action::set_text_selection};
        r.selection = accesskit::TextSelection{{note->children[0], 1}, {note->children[1], 1}};
        const Envelope e = mirror.perform(r);
        expect(e.exit_code() == std::optional<int>(0)) << e.ndjson();
        rt.frame({seconds(0), {}});
        // Nothing in the tree changed, yet the caret moved: told.
        const auto moved = mirror.refresh();
        const accesskit::Node* again = find(moved.nodes, "main/note");
        expect(again == nullptr) << "not focused: the caret is read when the field is focused, or when the tree changes";
        (void)rt.semantic_node(rt.find("main/note"));
        expect(rt.text_layout(rt.find("main/note"))->anchor == 1 && rt.text_layout(rt.find("main/note"))->focus == 4) << "graphemes 1 to 4: runs and characters to the field's own offsets";
        (void)unused;
    };

    "without a bridge installed: no service, an adapter refused, the mirror as anywhere"_test = [] {
        Runtime rt(options());
        App app;
        rt.mount("main", app.view());
        rt.frame({seconds(0), {}});
        a11y::Mirror mirror(rt, {.name = "Notes"});
        (void)mirror.refresh();
        expect(!a11y::available() && a11y::service() == "none");
        auto adapter = a11y::Adapter::attach(mirror, nullptr);
        expect(!adapter.has_value()) << "refused, saying why";
        if (!adapter)
            expect(adapter.error().message.contains("omui.accessibility.service") && adapter.error().message.contains("accessibility-bridge"))
                << "the slot and the way out: " << adapter.error().message;
        expect(mirror.size() > 0) << "the mapping works without a service";
    };
}};
