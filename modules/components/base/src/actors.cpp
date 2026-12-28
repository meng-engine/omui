module omui.ui.base;

import std;
import omui.core;
import omui.view;
import meng.agent;
import mrender.vector;

namespace omui {

using namespace marks;

namespace {

constexpr float row_h = 28, pad_x = 8, time_w = 44, dot = 8;

// "{code}" and "{agent}" in a phrase, filled in.
std::string filled(std::string text, const AgentLink& l) {
    const std::string agent = l.agent.empty() ? std::string("Your agent") : l.agent;  // held: the views below read it
    for (const auto& [key, with] : {std::pair<std::string_view, std::string_view>{"{code}", l.code}, {"{agent}", agent}})
        for (auto at = text.find(key); at != std::string::npos; at = text.find(key, at + with.size())) text.replace(at, key.size(), with);
    return text;
}

// A path as a record says it: its last two segments (the node and what holds it); the window's, app.
std::string short_path(std::string_view path) {
    if (path.empty()) return "app";
    int seen = 0;
    for (std::size_t i = path.size(); i-- > 0;)
        if (path[i] == '/' && ++seen == 2) return std::format("…{}", path.substr(i));
    return std::string(path);
}

// What an action was given, briefly: its value, else its arguments.
std::string given(const Value& args) {
    if (args.is_null()) return {};
    if (const auto* m = args.map(); m && m->size() == 1 && args.get("value")) return args.get("value")->json();
    std::string j = args.json();
    if (j == "{}") return {};
    return j.size() > 40 ? j.substr(0, 39) + "…" : j;
}

// Who, as a record says it: the actor's own name (agent:guide → guide).
// What a card over the page should not cover: the boxes of the page's leaves and the words
// a node draws itself (window coordinates), but the presence's own and those inside the node acted on.
std::vector<Rect> page_leaves(const Services& services, NodeId presence, const Rect& acted_on) {
    NodeId top = presence;
    while (services.parent(top)) top = services.parent(top);
    std::vector<Rect> out;
    std::vector<NodeId> pending{top};
    for (std::size_t visited = 0; !pending.empty() && visited < 4096; ++visited) {
        const NodeId node = pending.back();
        pending.pop_back();
        if (node == presence) continue;
        out.append_range(services.written(node));
        const auto children = services.children(node);
        if (!children.empty()) {
            pending.insert(pending.end(), children.begin(), children.end());
            continue;
        }
        const Rect box = services.bounds(node);
        const bool inside = box.x >= acted_on.x && box.y >= acted_on.y && box.right() <= acted_on.right() && box.bottom() <= acted_on.bottom();
        if (!box.empty() && !inside) out.push_back(box);
    }
    return out;
}

// Whether the hit test finds `node` at some point of `box` (window coordinates; a point where it has no size): the node
// itself, something inside it, or what holds it where it takes no hits. What another surface covers is not found.
bool reached(const Services& services, NodeId node, const Rect& box) {
    if (!node) return false;
    const auto within = [&](NodeId outer, NodeId inner) {
        for (; inner; inner = services.parent(inner))
            if (inner == outer) return true;
        return false;
    };
    const float across = std::min(2.0f, box.width / 2), down = std::min(2.0f, box.height / 2);
    for (const Point at : {Point{box.x + box.width / 2, box.y + box.height / 2}, Point{box.x + across, box.y + down}, Point{box.right() - across, box.y + down},
                           Point{box.x + across, box.bottom() - down}, Point{box.right() - across, box.bottom() - down}}) {
        const NodeId hit = services.hit_test(at);
        if (hit && (within(node, hit) || within(hit, node))) return true;
    }
    return false;
}

std::optional<std::uint64_t> entry_of(std::string_view key) {
    std::uint64_t i = 0;
    if (key.empty() || std::from_chars(key.data(), key.data() + key.size(), i).ec != std::errc{}) return std::nullopt;
    return i;
}

}  // namespace

void ActorLog::mounted() {
    status_.set_style("label");
    status_.set_max_lines(1);
    empty_.set_style("label");
    services().follow_actions(node(), true);  // a new record, a link's new state: laid out and stated again
}

void ActorLog::prop_changed(ActorLogProp) {
    if (!attached()) return;
    services().invalidate_layout(node());
    services().invalidate_semantics(node());
}

std::string ActorLog::phrase(std::string_view key) const {
    if (const Value* own = props.phrases.get(key); own && !own->as_string().empty()) return std::string(own->as_string());
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 10> english{{
        {"idle", "Your agent is not linked."},
        {"waiting", "Waiting for your agent — code {code}"},
        {"paired", "{agent} is linked"},
        {"lost", "{agent}'s bridge went; looking for it again"},
        {"expired", "The code expired: link again for a new one"},
        {"stopped", "The link ended"},
        {"empty", "No agent has acted here."},
        {"undo", "Undo"},
        {"asked", "asked you"},
        {"refused", "refused"},
    }};
    for (const auto& [k, v] : english)
        if (k == key) return std::string(v);
    return std::string(key);
}

std::string ActorLog::status() const {
    if (!props.link || !attached()) return {};
    const AgentLink& l = services().agent_link();
    if (l.state == "unavailable") return {};
    return filled(phrase(l.state), l);
}

std::vector<const ActionEntry*> ActorLog::records() const {
    std::vector<const ActionEntry*> out;
    if (!attached()) return out;
    const auto journal = services().action_journal();
    const std::size_t limit = static_cast<std::size_t>(std::max<std::int64_t>(0, props.limit));
    // Not the undos asked of its own records: the scope's undo they performed is the record of it.
    const std::string own = services().path(node()) + "/";
    for (auto it = journal.rbegin(); it != journal.rend() && out.size() < limit; ++it)
        if (it->actor.starts_with(props.actors) && !it->path.starts_with(own)) out.push_back(&*it);
    std::ranges::reverse(out);
    return out;
}

std::string ActorLog::said(const ActionEntry& e) const {
    const std::string args = given(e.args);
    const std::string tag = e.exit_code == spec::exit_code::success      ? std::string()
                            : e.exit_code == spec::exit_code::needs_answer ? std::format(" — {}", phrase("asked"))
                                                                           : std::format(" — {}", phrase("refused"));
    return std::format("{} {} {}{}{}{}", who(e.actor), e.action, short_path(e.path), args.empty() ? "" : " ", args, tag);
}

Size ActorLog::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    const std::size_t n = records().size();
    const float h = (status().empty() ? 0.0f : row_h) + static_cast<float>(std::max<std::size_t>(n, 1)) * row_h;
    return {width.value_or(320), height.value_or(h)};
}

void ActorLog::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    const float w = ctx.size.width;
    float y = 0;
    if (const std::string st = status(); !st.empty()) {
        // The link: a dot in its state's colour, then what it is.
        const std::string& state = services().agent_link().state;
        const Color c = state == "paired"                         ? th.color("success")
                        : state == "waiting"                      ? th.color("accent")
                        : state == "lost" || state == "expired"   ? th.color("warning")
                                                                  : th.color("text_disabled");
        ctx.list.fill_round_rect({pad_x, y + (row_h - dot) / 2, dot, dot}, CornerRadii::all(dot / 2), mrender::Paint::solid(c));
        status_.set_text(st);
        const Size t = status_.measure(ctx.services, th.color("text"), w - (2 * pad_x + dot + 8));
        status_.paint(ctx, {pad_x + dot + 8, y + (row_h - t.height) / 2}, th.color("text"));
        y += row_h;
    }
    const auto recs = records();
    rows_.clear();
    undo_at_.clear();
    shown_.clear();
    if (recs.empty()) {
        empty_.set_text(phrase("empty"));
        const Size t = empty_.measure(ctx.services, th.color("text_muted"), w - 2 * pad_x);
        empty_.paint(ctx, {pad_x, y + (row_h - t.height) / 2}, th.color("text_muted"));
        return;
    }
    times_.resize(recs.size());
    texts_.resize(recs.size());
    undos_.resize(recs.size());
    // When, from its actors' first record on: how far into their session each came.
    double since = recs.front()->at;
    for (const ActionEntry& e : services().action_journal())
        if (e.actor.starts_with(props.actors)) {
            since = e.at;
            break;
        }
    for (std::size_t i = 0; i < recs.size(); ++i) {
        const ActionEntry& e = *recs[i];
        const Rect r{0, y, w, row_h};
        rows_.push_back(r);
        shown_.push_back(e.id);
        if (hover_ == static_cast<int>(i)) ctx.list.fill_round_rect(r, CornerRadii::all(4), mrender::Paint::solid(th.color("surface_variant")));
        // When (m:ss since the first), what, and its Undo while it is the last its history holds.
        parts::Label& when = times_[i];
        when.set_style("caption");
        const auto s = static_cast<std::int64_t>(e.at - since);
        when.set_text(std::format("{}:{:02}", s / 60, s % 60));
        const Size tw = when.measure(ctx.services, th.color("text_muted"));
        when.paint(ctx, {pad_x, y + (row_h - tw.height) / 2}, th.color("text_muted"));
        float right = w - pad_x;
        Rect undo_box{};
        if (services().undoes(e.id)) {
            parts::Label& u = undos_[i];
            u.set_style("label");
            u.set_text(phrase("undo"));
            const Size uw = u.measure(ctx.services, th.color("accent"));
            undo_box = {right - uw.width - 8, y + 4, uw.width + 8, row_h - 8};
            u.paint(ctx, {undo_box.x + 4, y + (row_h - uw.height) / 2}, th.color("accent"));
            right = undo_box.x - 8;
        }
        undo_at_.push_back(undo_box);
        parts::Label& text = texts_[i];
        text.set_style("label");
        text.set_max_lines(1);
        text.set_text(said(e));
        const Color tc = e.exit_code == spec::exit_code::success ? th.color("text") : th.color("text_muted");
        const Size t = text.measure(ctx.services, tc, std::max(0.0f, right - (pad_x + time_w)));
        text.paint(ctx, {pad_x + time_w, y + (row_h - t.height) / 2}, tc);
        y += row_h;
    }
}

void ActorLog::paint_over(PaintContext& ctx) const {
    if (!(ctx.state.focused && ctx.state.focus_visible) || focus_ >= rows_.size()) return;
    parts::focus_ring(ctx, rows_[focus_], CornerRadii::all(4));
}

void ActorLog::point(int row) {
    const auto journal = services().action_journal();
    if (row >= 0 && static_cast<std::size_t>(row) < shown_.size() && shown_[row] >= 1 && shown_[row] <= journal.size()) {
        services().point_out(node(), journal[shown_[row] - 1].path);
        pointing_ = true;
    } else if (pointing_) {
        services().point_out(node(), "");
        pointing_ = false;
    }
}

bool ActorLog::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* p = std::get_if<PointerEvent>(&e)) {
        int over = -1;
        for (std::size_t i = 0; i < rows_.size(); ++i)
            if (rows_[i].contains(ctx.local)) over = static_cast<int>(i);
        if (p->kind == PointerKind::leave) over = -1;
        if (over != hover_) {
            hover_ = over;
            point(over);  // the node it acted on, outlined: not a cursor
            ctx.repaint();
        }
        if (p->kind == PointerKind::up && over >= 0 && undo_at_[over].contains(ctx.local)) {
            (void)undo(shown_[over], nullptr);
            return true;
        }
        return over >= 0 && (p->kind == PointerKind::down || p->kind == PointerKind::up);
    }
    if (const auto* k = std::get_if<KeyEvent>(&e); k && k->kind == KeyKind::down && (k->key == Key::enter || k->key == Key::space)) {
        if (focus_ < shown_.size() && services().undoes(shown_[focus_])) (void)undo(shown_[focus_], nullptr);
        return true;
    }
    return false;
}

ActResult ActorLog::undo(std::uint64_t entry, const Actor* actor) {
    if (!services().undo_entry(entry, actor))
        return ActResult::fail(std::format("action {} is not the last its history holds now: undo what came after it first", entry));
    emit_undone(static_cast<std::int64_t>(entry));
    services().invalidate_paint(node());
    return ActResult::done(Value(static_cast<std::int64_t>(entry)));
}

spec::SemanticNode ActorLog::item(std::string_view path, const ActionEntry& e) const {
    spec::SemanticNode n;
    n.id = std::format("{}/{}", path, e.id);
    n.role = Role::list_item;
    n.name = said(e);
    n.value = Value{}.set("actor", e.actor).set("action", e.action).set("node", e.path).set("args", e.args).set("at", e.at).set(
        "exit_code", static_cast<std::int64_t>(e.exit_code));
    for (std::size_t i = 0; i < shown_.size() && attached(); ++i)
        if (shown_[i] == e.id) {
            const Rect b = services().bounds(node());
            n.bounds = {b.x + rows_[i].x, b.y + rows_[i].y, rows_[i].width, rows_[i].height};
        }
    if (attached() && services().undoes(e.id)) n.actions.push_back({"undo", Effect::reversible, {}, {}, {}});
    return n;
}

void ActorLog::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = "What agents did here";
    const std::string state = attached() ? services().agent_link().state : std::string("unavailable");
    node.value = Value{}.set("link", state).set("records", static_cast<std::int64_t>(records().size()));
}

std::vector<spec::SemanticNode> ActorLog::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    for (const ActionEntry* e : records()) out.push_back(item(path, *e));
    return out;
}

std::optional<spec::SemanticNode> ActorLog::virtual_item(std::string_view path, std::string_view key) const {
    const auto id = entry_of(key);
    if (!id) return std::nullopt;
    for (const ActionEntry* e : records())
        if (e->id == *id) return item(path, *e);
    return std::nullopt;
}

ActResult ActorLog::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    const auto id = entry_of(key);
    if (!id || action != "undo") return ActResult::fail(std::format("a record is undone, not '{}'", action));
    return undo(*id, ctx.actor);
}

ActResult ActorLog::next(ActContext&) {
    if (focus_ + 1 < shown_.size()) ++focus_, services().invalidate_paint(node());
    point(static_cast<int>(focus_));
    return ActResult::done();
}

ActResult ActorLog::previous(ActContext&) {
    if (focus_ > 0) --focus_, services().invalidate_paint(node());
    point(static_cast<int>(focus_));
    return ActResult::done();
}

// ── Who is at work here ──

namespace {

// The person at this window (the runtime's own name for what the system's devices do): never shown to themselves.
constexpr std::string_view own_participant = "person:user";

// A participant to show: a person or an agent but this window's own, whose name begins with `actors`.
bool at_work(std::string_view participant, std::string_view actors) {
    return participant != own_participant && (participant.starts_with("agent:") || participant.starts_with("person:")) && participant.starts_with(actors);
}

// The node an address of the presence book or of a claim names: subject `ui`'s is a node's path; a runtime claim's part
// is a path, read back from its first segment and the rest.
NodeId node_of(const Services& services, const meng::agent::Target& target) {
    if (target.subject == "ui") return services.find(target.at);
    return services.find(target.at.empty() ? target.subject : std::format("{}/{}", target.subject, target.at));
}

// The node that shows a target, and where in window coordinates: the node the address names, at the point when the
// place says one; else, of the nodes that show a place of a domain's (Element::shows), the largest.
Rect seen(const Services& services, NodeId node) {
    // Where it is drawn; one that has not been drawn yet, where it is laid out.
    const Rect drawn = services.drawn_bounds(node);
    return drawn.empty() ? services.bounds(node) : drawn;
}
struct Where {
    NodeId node{};
    Rect   at;
};
std::optional<Where> where_shown(const Services& services, const meng::agent::Target& target, const meng::agent::Place* place) {
    if (const NodeId node = node_of(services, target)) {
        const Rect box = seen(services, node);
        if (box.empty()) return std::nullopt;
        if (place && place->count == 2) return Where{node, {box.x + static_cast<float>(place->at[0]), box.y + static_cast<float>(place->at[1]), 0, 0}};
        return Where{node, box};
    }
    std::optional<Where> out;
    float largest = 0;
    for (const auto& [node, at] : services.shown(target, place)) {
        const Rect box = seen(services, node);
        // Of nodes as large — what draws a document and the boxes laid over it —, the one that says it more closely.
        const float area = box.width * box.height;
        const bool alike = out && std::abs(area - largest) <= largest * 0.001f;
        if (alike ? at.width * at.height < out->at.width * out->at.height : area > largest) largest = std::max(largest, area), out = Where{node, at};
    }
    return out;
}

// The participants here, in the order they came in — acting, saying, holding, pointing — and when each was last at work.
struct Came {
    std::vector<std::string>      order;
    std::map<std::string, double> latest;
};
Came who_came(const Services& services, const JournalRead& journal, std::string_view actors) {
    Came out;
    const auto seen = [&](std::string_view actor, double at) {
        const std::string one = meng::agent::participant_of(actor);
        if (!at_work(one, actors) || one == services.window_person()) return;
        if (std::ranges::find(out.order, one) == out.order.end()) out.order.push_back(one);
        out.latest[one] = std::max(out.latest[one], at);
    };
    for (const JournalRead::One& one : journal.who) seen(one.actor, one.latest);
    for (const AgentNote& note : services.agent_notes()) seen(note.actor, note.at);
    for (const meng::agent::Claim& held : services.claims()) seen(held.actor, held.since);
    if (const meng::agent::Presence* book = services.presence())
        for (const meng::agent::Participant& one : book->all()) seen(one.actor, std::max({one.came, one.pointed, one.focused, one.selected}));
    return out;
}

// One participant as a model, but for its marks and its colour.
AgentPresenceState presence_of(const Services& services, const JournalRead& journal, const std::string& actor, std::size_t trail) {
    AgentPresenceState out;
    out.actor = actor;
    const auto theirs = [&](std::string_view other) { return meng::agent::participant_of(other) == actor; };
    const auto step_of = [&](const JournalRead::Act& e) {
        PresenceStep step{e.path, e.action, {}, e.at};
        if (const NodeId n = services.find(e.path); n) step.bounds = seen(services, n);
        return step;
    };
    std::span<const JournalRead::Act> acted;  // theirs, oldest first
    if (const auto one = std::ranges::find(journal.who, actor, &JournalRead::One::actor); one != journal.who.end()) acted = one->runs;
    out.asking = !acted.empty() && acted.back().exit_code == spec::exit_code::needs_answer;
    out.taken_over = services.taken_over();
    for (const AgentNote& note : services.agent_notes())
        if (theirs(note.actor)) out.note = note;
    // What they were about to do is over with the next thing they did.
    if (out.note && out.note->under_way && !acted.empty() && acted.back().at > out.note->at) out.note->under_way = false;
    for (const meng::agent::Claim& held : services.claims())
        if (theirs(held.actor)) out.claims.push_back(held);

    // Where they are: the book's pointer; the journal's newest node where they have never had one (an agent acting by
    // calls, whose focus or selection alone the book holds).
    const meng::agent::Presence* book = services.presence();
    const meng::agent::Participant* known = book ? book->of(actor) : nullptr;
    if (known && known->pointer) {
        const meng::agent::Target& target = known->pointer->target;
        const NodeId n = node_of(services, target);
        const std::optional<Rect> at = n ? std::optional<Rect>(seen(services, n)) : place_shown(services, target, nullptr);
        if (at) {
            // A domain's place is said by its subject and address.
            PresenceStep step{n ? services.path(n) : std::format("{}/{}", target.subject, target.at), {}, *at, known->pointed};
            // What they did there, in its own word; else what they do with the pointer (press, drag).
            const auto newest_first = acted | std::views::reverse;
            const auto there = std::ranges::find(newest_first, step.path, &JournalRead::Act::path);
            if (there != newest_first.end()) step.action = there->action;
            else if (known->pointer->doing.find('.') == std::string::npos) step.action = known->pointer->doing;
            out.now = std::move(step);
        }
    } else if ((!known || known->pointed == 0) && !acted.empty()) {
        out.now = step_of(acted.back());
    }
    // A note that names a node points there while they are nowhere else (a replay's step: its maker at what it built).
    if (!out.now && out.note && !out.note->node.empty())
        if (const NodeId n = services.find(out.note->node); n) out.now = PresenceStep{out.note->node, "", seen(services, n), out.note->at};

    // The steps before, one a node: a slider dragged in ten writes is one step.
    std::string_view last = out.now ? std::string_view(out.now->path) : std::string_view();
    for (const JournalRead::Act& e : acted | std::views::reverse) {
        if (out.trail.size() >= trail) break;
        if (e.path == last) continue;
        if (PresenceStep step = step_of(e); !step.bounds.empty()) out.trail.push_back(std::move(step)), last = e.path;
    }
    std::ranges::reverse(out.trail);
    return out;
}

// Whether one of a participant's own frames is round what they point at whole.
bool framed(std::span<const ParticipantMark> marks, const ParticipantMark& pointer) {
    return std::ranges::any_of(marks, [&](const ParticipantMark& one) { return one.kind != MarkKind::pointer && one.participant == pointer.participant && one.subject == pointer.subject && one.address == pointer.address; });
}

// Where the place of a step is now: a node's box, or what shows a domain's place, said as its subject and address.
Rect place_of_step(const Services& services, std::string_view path) {
    if (const NodeId node = services.find(path)) return seen(services, node);
    const auto slash = path.find('/');
    if (slash == std::string_view::npos) return {};
    return place_shown(services, {std::string(path.substr(0, slash)), std::string(path.substr(slash + 1))}, nullptr).value_or(Rect{});
}

// Each state its colour (the book's number) and its marks: the books' where they are on the page, and a pointer at
// where it is when the book has none to place.
void mark(const Services& services, std::vector<AgentPresenceState>& states) {
    const std::vector<meng::agent::Claim> claims = services.claims();
    const meng::agent::Presence nobody;
    const meng::agent::Presence* const known = services.presence();
    const meng::agent::Presence& book = known ? *known : nobody;
    for (AgentPresenceState& state : states) state.hue = book.number(state.actor);
    // The person at the window has no marks here, and takes no colour from those who have.
    const std::string_view person = services.window_person();
    std::vector<ParticipantMark> marks = participant_marks(book, claims, person.empty() ? own_participant : person, services.now().count(),
                                                           [&](const meng::agent::Target& target, const meng::agent::Place* place) { return place_shown(services, target, place); });
    for (AgentPresenceState& state : states) {
        state.role = services.role_of(state.actor);
        for (const ParticipantMark& one : marks)
            if (one.participant == state.actor) state.marks.push_back(one);
        auto pointer = std::ranges::find(state.marks, MarkKind::pointer, &ParticipantMark::kind);
        if (pointer == state.marks.end() && state.now && !state.now->bounds.empty()) {
            state.marks.push_back({.kind = MarkKind::pointer, .participant = state.actor, .role = {}, .hue = state.hue, .box = state.now->bounds, .address = state.now->path, .subject = "ui",
                                   .property = {}, .subtree = false, .doing = {}, .rested = 0});
            pointer = std::prev(state.marks.end());
        }
        if (pointer != state.marks.end() && state.now) pointer->doing = state.now->action;
        if (pointer != state.marks.end()) pointer->framed = framed(state.marks, *pointer);
        name_one(state.marks, [](const ParticipantMark&) { return true; });
        for (ParticipantMark& one : state.marks) one.role = state.role;
    }
}

}  // namespace

std::optional<Rect> place_shown(const Services& services, const meng::agent::Target& target, const meng::agent::Place* place) {
    const std::optional<Where> found = where_shown(services, target, place);
    return found ? std::optional<Rect>(found->at) : std::nullopt;
}

namespace {

// The one that acted last of those asked for, from what was read of the journal.
AgentPresenceState last_state(const Services& services, const JournalRead& journal, std::string_view actors, std::size_t trail) {
    const Came came = who_came(services, journal, actors);
    if (came.order.empty()) return {};
    // Who acted last; with no action among them, who was last at work.
    std::string last = *std::ranges::max_element(came.order, {}, [&](const std::string& actor) { return came.latest.at(actor); });
    std::uint64_t newest = 0;
    for (const JournalRead::One& one : journal.who)
        if (at_work(one.actor, actors) && !one.runs.empty() && one.runs.back().id > newest) newest = one.runs.back().id, last = one.actor;
    std::vector<AgentPresenceState> out{presence_of(services, journal, last, trail)};
    mark(services, out);
    return std::move(out.front());
}

std::vector<AgentPresenceState> all_states(const Services& services, const JournalRead& journal, std::string_view actors, std::size_t trail, std::size_t limit) {
    Came came = who_came(services, journal, actors);
    std::vector<std::string> shown = came.order;
    // At most `limit`: the latest at work, kept in the order they came in.
    while (shown.size() > limit)
        shown.erase(std::ranges::min_element(shown, {}, [&](const std::string& actor) { return came.latest.at(actor); }));
    std::vector<AgentPresenceState> out;
    for (const std::string& actor : shown) out.push_back(presence_of(services, journal, actor, trail));
    mark(services, out);
    return out;
}

}  // namespace

void JournalRead::to(std::span<const ActionEntry> journal, std::string_view without) {
    constexpr std::size_t kept = 64;  // of one participant's steps: more than a trail can show
    if (without != except || read > journal.size() || (read > 0 && journal[read - 1].id != last)) *this = {.except = std::string(without)};
    for (; read < journal.size(); ++read) {
        const ActionEntry& entry = journal[read];
        last = entry.id;
        if (!except.empty() && entry.path.starts_with(except)) continue;
        const std::string actor = meng::agent::participant_of(entry.actor);
        auto one = std::ranges::find(who, actor, &One::actor);
        if (one == who.end()) one = who.insert(who.end(), {.actor = actor, .latest = 0, .runs = {}});
        one->latest = std::max(one->latest, entry.at);
        if (one->runs.empty() || one->runs.back().path != entry.path) {
            if (one->runs.size() >= kept) one->runs.erase(one->runs.begin());
            one->runs.emplace_back();
        }
        one->runs.back() = {entry.id, entry.path, entry.action, entry.exit_code, entry.at};
    }
}

AgentPresenceState agent_presence_state(const Services& services, std::string_view actors, std::size_t trail, std::string_view except) {
    JournalRead journal;
    journal.to(services.action_journal(), except);
    return last_state(services, journal, actors, trail);
}

std::vector<AgentPresenceState> agent_presence_states(const Services& services, std::string_view actors, std::size_t trail, std::string_view except,
                                                      std::size_t limit) {
    JournalRead journal;
    journal.to(services.action_journal(), except);
    return all_states(services, journal, actors, trail, limit);
}

Color agent_ink(const Theme& theme, std::size_t hue) {
    // Apart from cyan (the theme's agent) and from one another; mid-tones, read on light and dark alike.
    static constexpr std::array<std::uint32_t, 7> others{0x7c3aed, 0xd97706, 0xe11d48, 0x059669, 0x2563eb, 0xc026d3, 0xea580c};
    if (hue == 0) return theme.color("agent", Color::hex(0x0891b2));
    return Color::hex(others[(hue - 1) % others.size()]);
}

bool operator==(const ParticipantMark&, const ParticipantMark&) noexcept = default;

std::string_view mark_part(MarkKind kind) noexcept {
    switch (kind) {
        case MarkKind::pointer: return "pointer";
        case MarkKind::selection: return "selection";
        case MarkKind::claim: return "claim";
        case MarkKind::focus: return "focus";
    }
    return "pointer";
}

std::string mark_said(const ParticipantMark& mark) {
    const std::string_view name = who(mark.participant);
    const std::string doing = mark.doing.empty() ? std::string() : " · " + mark.doing;
    switch (mark.kind) {
        case MarkKind::pointer: return std::format("{} points here{}", name, doing);
        case MarkKind::selection: return std::format("{} has this selected{}", name, doing);
        case MarkKind::claim: return std::format("{} holds{}{}", name, mark.property.empty() ? std::string(" this") : " " + mark.property, doing);
        case MarkKind::focus: return std::format("{} types here{}", name, doing);
    }
    return std::string(name);
}

void paint_mark(PaintContext& ctx, const ParticipantMark& mark, parts::Label& label, std::vector<Rect>* taken, std::span<const Rect> avoid, const hanim::RecipePose& look) {
    const Theme& theme = ctx.theme;
    const MarkStyle& style = theme.mark(mark_part(mark.kind), mark.participant, mark.role);
    if (style.hidden || look.opacity <= 0) return;
    auto& out = ctx.list;
    const Color ink = mark_ink(theme, style, mark.hue);
    const MarkStyle& words = theme.mark("label", mark.participant, mark.role);
    // One part a participant for what moves as one thing (its pointer, its focus); one a place for what they hold or have selected.
    const bool single = mark.kind == MarkKind::pointer || mark.kind == MarkKind::focus;
    const std::string id = single ? mark.participant : std::format("{}|{}|{}", mark.participant, mark.address, mark.property);
    const std::string_view kind = mark_part(mark.kind);
    // The name on a pill of the participant's colour, beside `subject` (what it names).
    const auto name = [&](std::string text, const Rect& subject) {
        if (words.hidden || !mark.named) return;
        const Rect pill = beside(ctx, subject, name_size(ctx, label, std::move(text)), taken, avoid);
        if (taken) taken->push_back(pill);
        paint_name(ctx, label, std::format("{}|{}", id, kind), words, ink, pill, look.opacity);
    };
    if (mark.kind == MarkKind::pointer && (mark.box.width > 0 || mark.box.height > 0)) {
        const Rect frame = corners_of(mark.box);
        ctx.part({.role = "pointer", .id = id, .allocation = frame, .kind = mrender::PartKind::box}, [&] {
            if (!mark.framed) parts::agent_corners(out, frame, faded(ink, look.opacity), arm_of(mark.box), style.width);
        });
        name(pointing_words(mark), frame);
        return;
    }
    if (mark.kind == MarkKind::pointer) {
        const Point at{mark.box.x, mark.box.y};
        const MarkFigure& figure = style.figure;
        // At rest (or a figure that does not read): a dot at the place pointed at.
        const bool resting = style.stay > 0 && mark.rested >= style.stay;
        const Rect drawn{at.x - figure.hot.x, at.y - figure.hot.y, figure.box.width, figure.box.height};
        ctx.part({.role = "pointer", .id = id, .allocation = drawn}, [&] { paint_figure(out, theme, style, ink, at, look.pose, static_cast<float>(look.opacity), resting ? 1.0f : 0.0f); });
        // The name stands off the figure's box, never over the place pointed at; a dot at rest goes unnamed.
        if (!resting) name(pointing_words(mark), drawn);
        return;
    }
    const float grow = mark.kind == MarkKind::focus ? 3.0f : 2.0f;
    const Rect frame{mark.box.x - grow, mark.box.y - grow, mark.box.width + 2 * grow, mark.box.height + 2 * grow};
    ctx.part({.role = kind, .id = id, .allocation = frame, .kind = mrender::PartKind::box}, [&] { paint_frame(out, theme, style, ink, frame, look, style.width); });
    // Held, it is said whole: who, the property, what for.
    name(mark.kind == MarkKind::claim ? mark_said(mark) : std::string(who(mark.participant)), frame);
}

std::vector<ParticipantMark> participant_marks(const meng::agent::Presence& book, std::span<const meng::agent::Claim> claims, std::string_view self, double now,
                                               const MarkPlace& place) {
    const std::string own = meng::agent::participant_of(self);
    std::vector<ParticipantMark> out;
    for (const meng::agent::Participant& one : book.all()) {
        if (one.actor == own) continue;
        const std::size_t colour = book.number(one.actor);
        if (one.pointer) {
            const meng::agent::Place* within = one.pointer->place.count ? &one.pointer->place : nullptr;
            if (const std::optional<Rect> at = place(one.pointer->target, within))
                out.push_back({.kind = MarkKind::pointer, .participant = one.actor, .role = {}, .hue = colour, .box = *at, .address = one.pointer->target.at, .subject = one.pointer->target.subject, .property = {},
                               .subtree = false, .doing = one.pointer->doing, .rested = std::max(0.0, now - one.pointed)});
        }
        for (const meng::agent::Target& target : one.selection)
            if (const std::optional<Rect> at = place(target, nullptr))
                out.push_back({.kind = MarkKind::selection, .participant = one.actor, .role = {}, .hue = colour, .box = *at, .address = target.at, .subject = target.subject, .property = {}, .subtree = false,
                               .doing = {}, .rested = 0});
        if (one.focus)
            if (const std::optional<Rect> at = place(*one.focus, nullptr))
                out.push_back({.kind = MarkKind::focus, .participant = one.actor, .role = {}, .hue = colour, .box = *at, .address = one.focus->at, .subject = one.focus->subject, .property = {}, .subtree = false,
                               .doing = {}, .rested = 0});
    }
    for (const meng::agent::Claim& held : claims) {
        const std::string actor = meng::agent::participant_of(held.actor);
        if (actor == own) continue;
        const std::size_t colour = book.number(actor);
        // A claim's part is "<subject>/<address>", or a subject's name for the whole of it.
        const auto slash = held.part.find('/');
        const meng::agent::Target target{held.part.substr(0, slash), slash == std::string::npos ? std::string() : held.part.substr(slash + 1)};
        if (const std::optional<Rect> at = place(target, nullptr))
            out.push_back({.kind = MarkKind::claim, .participant = actor, .role = {}, .hue = colour, .box = *at, .address = target.at, .subject = target.subject, .property = held.property,
                           .subtree = held.subtree, .doing = held.intent, .rested = 0});
    }
    for (ParticipantMark& mark : out)
        if (mark.kind == MarkKind::pointer) mark.framed = framed(out, mark);
    // Pointers over frames, in the order they were found.
    std::ranges::stable_partition(out, [](const ParticipantMark& mark) { return mark.kind != MarkKind::pointer; });
    return out;
}

Element presence_marks(std::vector<ParticipantMark> marks, std::string id) {
    if (marks.empty()) return box({.id = std::move(id)});
    std::string said;
    for (const ParticipantMark& mark : marks) said += std::format("{}{}", said.empty() ? "" : "; ", mark_said(mark));
    std::string words = mark_said(marks.front());
    if (marks.size() > 1) words += std::format(" +{}", marks.size() - 1);
    constexpr float dot = 8, step = 11;
    const float width = step * static_cast<float>(marks.size()) - (step - dot);
    auto dots = painter({.width = width,
                         .height = dot,
                         .role = Role::image,
                         .paint = [marks](PaintContext& ctx) {
                             const Rect box = ctx.content;
                             float x = box.x;
                             const float y = box.y + (box.height - dot) / 2;
                             for (const ParticipantMark& mark : marks) {
                                 const Color ink = agent_ink(ctx.theme, mark.hue);
                                 ctx.list.fill_round_rect({x, y, dot, dot}, CornerRadii::all(dot / 2), mrender::Paint::solid(ink));
                                 // Only looking: a ring (the inside the surface's colour again).
                                 if (mark.kind != MarkKind::claim)
                                     ctx.list.fill_round_rect({x + 2, y + 2, dot - 4, dot - 4}, CornerRadii::all(dot / 2 - 2), mrender::Paint::solid(ctx.theme.color("surface")));
                                 x += step;
                             }
                         }});
    // Where there is little room the words are cut short, not what stands beside them.
    Element told = text({.text = std::move(words), .style = "caption", .color = "text_muted", .max_lines = 1});
    told.prop("min_width", Source{Value(0.0), {}, {}});
    return row({.id = std::move(id), .min_width = 0, .gap = 4, .align = "center", .label = std::move(said)}, {std::move(dots), std::move(told)});
}

void show_agent_presence(Runtime& runtime) {
    if (runtime.valid(runtime.find(agent_presence_slot))) return;
    runtime.set_slot_presented(agent_presence_slot, false);
    runtime.mount(agent_presence_slot, agent_presence({.id = "presence"}));
}

std::optional<ActsLevel> parse_acts_level(std::string_view name) noexcept {
    if (name == "full") return ActsLevel::full;
    if (name == "pointer") return ActsLevel::pointer;
    if (name == "marks") return ActsLevel::marks;
    if (name == "off") return ActsLevel::off;
    return std::nullopt;
}

namespace {
PresenceMotionMaker made_by = nullptr;  // of the program: set once, before its windows
}  // namespace

void provide_presence_motion(PresenceMotionMaker make) noexcept { made_by = make; }

void AgentPresence::mounted() {
    if (made_by) motion_ = made_by();
    tag_.set_style("caption");
    tag_.set_max_lines(1);
    card_.set_style("label");
    card_.set_max_lines(2);
    services().follow_actions(node(), true);
    services().follow_presence(node(), true);
    follow();
}

AgentPresence::~AgentPresence() {
    if (again_ && attached()) services().cancel(again_);
}

void AgentPresence::again_at(double when) const {
    if (again_) services().cancel(again_);
    again_ = 0;
    if (when == std::numeric_limits<double>::infinity()) return;
    again_ = services().ambient_after(seconds(std::max(0.0, when - services().now().count())), [this] {
        again_ = 0;
        services().invalidate_paint(node());
    });
}

ActsLevel AgentPresence::level() const {
    if (props.skin == AgentPresenceSkin::none || props.shown == AgentPresenceShown::off) return ActsLevel::off;
    const ActsLevel wanted = props.shown == AgentPresenceShown::full ? ActsLevel::full : props.shown == AgentPresenceShown::pointer ? ActsLevel::pointer : ActsLevel::marks;
    return !motion_ || (attached() && services().less_motion()) ? std::max(wanted, ActsLevel::marks) : wanted;
}

MarkPlace AgentPresence::place() const {
    return [this, self = services().bounds(node())](const meng::agent::Target& target, const meng::agent::Place* place) {
        std::optional<Rect> at = place_shown(services(), target, place);
        if (at) at->x -= self.x, at->y -= self.y;
        return at;
    };
}

void AgentPresence::follow() const {
    meng::agent::Acts* const book = services().acts();
    if (book == book_) return;
    book_ = book;
    told_.reset();
    if (!book) return;
    // Told as an act begins — where its places are before its request runs — and as it has ended.
    told_ = book->on_act([this, book](const meng::agent::Act& act) {
        if (!attached() || !at_work(act.actor, props.actors) || act.actor == services().window_person() || !motion_ || level() == ActsLevel::off) return;
        if (act.kind == meng::agent::ActKind::say && act.operation.ends_with(".intend")) return;  // their note says it, for as long as they are at it
        const meng::agent::Act* undone = act.kind == meng::agent::ActKind::undo ? book->of_batch(act.undoes) : nullptr;
        const double now = services().now().count();
        std::vector<Rect> foreseen = act.at > now ? services().foreseen(act.number) : std::vector<Rect>{};
        const Rect self = services().bounds(node());
        for (Rect& box : foreseen) box.x -= self.x, box.y -= self.y;
        motion_->tell(*this, act, undone, now, foreseen);
        services().invalidate_paint(node());
    });
}

void AgentPresence::prop_changed(AgentPresenceProp) {
    known_ = {};
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size AgentPresence::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw,
                            mlibs::layout::Available ah) {
    // As large as it is let be: it lies over what it shows.
    return {width.value_or(aw.is_definite() ? aw.value : 0), height.value_or(ah.is_definite() ? ah.value : 0)};
}

AgentPresenceState AgentPresence::state() const {
    if (!attached()) return {};
    journal_.to(services().action_journal(), services().path(node()) + "/");
    return last_state(services(), journal_, props.actors, static_cast<std::size_t>(std::max<std::int64_t>(0, props.trail)));
}

std::string AgentPresence::phrase(std::string_view key) const {
    if (const Value* own = props.phrases.get(key); own && !own->as_string().empty()) return std::string(own->as_string());
    if (key == "asks") return "{agent} asks you";
    if (key == "taken_over") return "You have taken over from {agent}";
    if (key == "intends") return "{agent}: {text}";
    if (key == "hands_back") return "{agent} hands back: {text}";
    return std::string(key);
}

std::string AgentPresence::said() const { return said_of(state()); }

std::vector<AgentPresenceState> AgentPresence::states() const {
    if (!attached()) return {};
    journal_.to(services().action_journal(), services().path(node()) + "/");
    return all_states(services(), journal_, props.actors, static_cast<std::size_t>(std::max<std::int64_t>(0, props.trail)), 6);
}

std::string AgentPresence::said_of(const AgentPresenceState& now) const {
    if (!now.now && !now.note) return {};
    const std::string agent(who(now.actor));
    const auto filled = [&](std::string text, std::string_view say = {}) {
        if (const auto at = text.find("{agent}"); at != std::string::npos) text.replace(at, 7, agent);
        if (const auto at = text.find("{text}"); at != std::string::npos) text.replace(at, 6, say);
        return text;
    };
    if (now.taken_over) return filled(phrase("taken_over"));
    if (now.asking) {
        std::string text = phrase("asks");
        if (const auto at = text.find("{agent}"); at != std::string::npos) text.replace(at, 7, agent);
        return props.asking.empty() ? text : std::format("{}: {}", text, props.asking);
    }
    if (now.note) return filled(phrase(now.note->hands_back ? "hands_back" : "intends"), now.note->text);
    return now.now->action.empty() ? std::format("{} {}", agent, short_path(now.now->path)) : std::format("{} {} {}", agent, now.now->action, short_path(now.now->path));
}

const std::vector<AgentPresenceState>& AgentPresence::known() const {
    const Services& from = services();
    const auto journal = from.action_journal();
    const auto notes = from.agent_notes();
    const std::vector<meng::agent::Claim> claims = from.claims();
    const meng::agent::Presence* const book = from.presence();
    // What each book has said last: the same, and only where things are is another.
    std::uint64_t held = claims.size();
    for (const meng::agent::Claim& claim : claims) held = held * 31 + std::bit_cast<std::uint64_t>(claim.since) + std::bit_cast<std::uint64_t>(claim.until);
    std::uint64_t said = notes.size();
    for (const AgentNote& note : notes) said = said * 31 + std::bit_cast<std::uint64_t>(note.at);
    const std::array<std::uint64_t, 8> of{1, journal.size(), journal.empty() ? 0 : journal.back().id, said, held, book ? book->revision() : 0, from.taken_over() ? 1u : 0u,
                                          std::hash<std::string_view>{}(from.window_person())};
    if (of != known_.of) {
        known_.of = of;
        known_.states = states();
        return known_.states;
    }
    for (AgentPresenceState& state : known_.states) {
        state.marks.clear();
        if (state.now) state.now->bounds = place_of_step(from, state.now->path);
        for (PresenceStep& step : state.trail) step.bounds = place_of_step(from, step.path);
    }
    mark(from, known_.states);
    return known_.states;
}

std::span<const Rect> AgentPresence::words() const {
    if (!words_) {
        const Rect self = services().bounds(node());
        words_ = page_leaves(services(), node(), {});
        for (Rect& leaf : *words_) leaf.x -= self.x, leaf.y -= self.y;
    }
    return *words_;
}

void AgentPresence::paint(PaintContext& ctx) const {
    if (props.skin == AgentPresenceSkin::none) return;
    follow();
    const ActsLevel level = this->level();
    if (level == ActsLevel::off) return;
    // Each one at work, in the order they came in; their names and cards kept apart.
    std::vector<Rect> taken;
    const std::vector<AgentPresenceState>& all = known();
    words_.reset();
    double again = std::numeric_limits<double>::infinity();
    if (level != ActsLevel::marks) {
        motion_->paint(*this, ctx, all, taken, again);
        return again_at(again);
    }
    const double now = services().now().count();
    for (const AgentPresenceState& one : all) paint_still(ctx, one, taken, again);
    // A pointer resting becomes a dot when its theme says.
    for (const AgentPresenceState& one : all)
        for (const ParticipantMark& mark : one.marks) {
            const float stay = ctx.theme.mark("pointer", mark.participant, mark.role).stay;
            if (mark.kind == MarkKind::pointer && mark.box.width == 0 && mark.box.height == 0 && stay > 0 && mark.rested < stay) again = std::min(again, now + stay - mark.rested);
        }
    again_at(again);
}

// Where everyone is, nothing moving.
void AgentPresence::paint_still(PaintContext& ctx, const AgentPresenceState& now, std::vector<Rect>& taken, double& again) const {
    const Theme& th = ctx.theme;
    const double time = services().now().count();
    const Color ink = agent_ink(th, now.hue);
    const Rect self = services().bounds(node());
    const auto local = [&](const Rect& r) { return Rect{r.x - self.x, r.y - self.y, r.width, r.height}; };
    const std::size_t others = taken.size();  // what the ones before took

    // The steps before: a dot at each, joined by a dotted line to the next, fainter the older; a step covered has none.
    if (now.now && !now.now->bounds.empty() && !now.trail.empty()) {
        std::vector<Point> stops;
        for (const PresenceStep& step : now.trail)
            if (reached(services(), services().find(step.path), step.bounds)) stops.push_back(local(step.bounds).center());
        if (reached(services(), services().find(now.now->path), now.now->bounds)) stops.push_back(local(now.now->bounds).center());
        ctx.part({.role = "trail", .id = now.actor, .kind = mrender::PartKind::content}, [&] {
            for (std::size_t i = 0; i + 1 < stops.size(); ++i) {
                const float age = static_cast<float>(i + 1) / static_cast<float>(stops.size());
                const Point a = stops[i], b = stops[i + 1];
                const float length = std::hypot(b.x - a.x, b.y - a.y);
                for (float d = 6; d < length - 6; d += 9) {
                    const float t = d / length;
                    ctx.list.fill_round_rect({a.x + (b.x - a.x) * t - 1.5f, a.y + (b.y - a.y) * t - 1.5f, 3, 3}, CornerRadii::all(1.5f),
                                             mrender::Paint::solid(ink.with_alpha(0.25f + 0.35f * age)));
                }
                ctx.list.fill_round_rect({a.x - 4, a.y - 4, 8, 8}, CornerRadii::all(4), mrender::Paint::solid(ink.with_alpha(0.3f + 0.4f * age)));
            }
        });
    }

    // Its marks: what it holds, has selected and types into, and where it points — those of what is not covered, and its
    // name at one of them: the pointer (a dot at rest says none), else the focus, else the selection, else what it holds.
    std::vector<ParticipantMark> drawn = uncovered(now, th);
    name_one(drawn, [&](const ParticipantMark& one) {
        const float stay = th.mark(mark_part(one.kind), one.participant, one.role).stay;
        return !(one.kind == MarkKind::pointer && one.box.width == 0 && one.box.height == 0 && stay > 0 && one.rested >= stay);
    });
    for (ParticipantMark& one : drawn) {
        one.box = local(one.box);
        if (one.kind == MarkKind::pointer) {
            one.doing = doing_words(now, time, again, 1);  // nothing moves: the seconds say it goes on
            if (work_of(now, time)) one.rested = 0, paint_work(ctx.list, ink, one.box.center(), 0, 1);
        }
        paint_mark(ctx, one, tag_, &taken, one.named ? words() : std::span<const Rect>());
    }
    paint_card(ctx, now, taken, others, time, again);
}

std::vector<ParticipantMark> AgentPresence::uncovered(const AgentPresenceState& now, const Theme& theme) const {
    std::vector<ParticipantMark> out;
    for (const ParticipantMark& one : now.marks) {
        if (theme.mark(mark_part(one.kind), one.participant, one.role).hidden) continue;
        const std::optional<Where> at = where_shown(services(), {one.subject, one.address}, nullptr);
        if (!at || reached(services(), at->node, one.box)) out.push_back(one);
    }
    return out;
}

// Waiting for the person, held by them, or handing back to them: a card beside the node. Nothing on it answers (S-10).
// Only what wants the person takes room over the page (D-469): what one is doing is a few words beside their name, and
// what one leaves behind is there as long as it takes to read; after that it is with what they said.
void AgentPresence::paint_card(PaintContext& ctx, const AgentPresenceState& now, std::vector<Rect>& taken, std::size_t others, double time, double& again) const {
    constexpr double handed_for = 8;  // seconds
    const bool hands = now.note && now.note->hands_back && time < now.note->at + handed_for;
    if (!now.now || now.now->bounds.empty() || !(now.asking || now.taken_over || hands)) return;
    if (hands) again = std::min(again, now.note->at + handed_for);
    const Theme& th = ctx.theme;
    const Color ink = agent_ink(th, now.hue);
    const Rect self = services().bounds(node());
    const auto local = [&](const Rect& r) { return Rect{r.x - self.x, r.y - self.y, r.width, r.height}; };
    const Rect at = local(now.now->bounds);
    const Rect box{at.x - 5, at.y - 5, at.width + 10, at.height + 10};
    card_.set_text(said_of(now));
    const Size t = card_.measure(ctx.services, th.color("text"), 260);
    // Beside the node, else under or over it — the first place on the page that hides nothing of it
    // (what it acts on least of all); where every place hides something, the one that hides least.
    const float width = t.width + 24, height = t.height + 16;
    const float across = std::clamp(box.x, 0.0f, std::max(0.0f, ctx.size.width - width));
    const std::array<Rect, 4> places{Rect{box.right() + 12, box.y + (box.height - height) / 2, width, height},
                                     Rect{box.x - 12 - width, box.y + (box.height - height) / 2, width, height},
                                     Rect{across, box.bottom() + 30, width, height}, Rect{across, box.y - 12 - height, width, height}};
    std::vector<Rect> leaves = page_leaves(services(), node(), now.now->bounds);
    for (Rect& leaf : leaves) leaf = local(leaf);
    leaves.insert(leaves.end(), taken.begin(), taken.begin() + static_cast<std::ptrdiff_t>(others));  // what another's names took
    Rect card = places[2];
    float least = std::numeric_limits<float>::infinity();
    for (const Rect& place : places) {
        if (place.x < 0 || place.y < 0 || place.right() > ctx.size.width || place.bottom() > ctx.size.height) continue;
        float hidden = overlap(place, box) * 4;
        for (const Rect& leaf : leaves) hidden += overlap(place, leaf);
        if (hidden < least) least = hidden, card = place;
        if (hidden == 0) break;
    }
    taken.push_back(card);
    ctx.part({.role = "card", .id = now.actor, .allocation = card, .kind = mrender::PartKind::box}, [&] {
        if (auto it = th.shadows.find("md"); it != th.shadows.end()) paint_shadow(ctx.list, card, th.radii(10), it->second);
        ctx.list.fill_round_rect(card, th.radii(10), mrender::Paint::solid(th.color("surface")));
        ctx.list.fill_round_rect({card.x, card.y + 8, 3, card.height - 16}, CornerRadii::all(1.5f), mrender::Paint::solid(ink));
        card_.paint(ctx, {card.x + 14, card.y + 8}, th.color("text"));
    });
}

void AgentPresence::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    // Everyone is found once, as for the drawing; the one that acted last is among them, or found alone.
    static const std::vector<AgentPresenceState> nobody;
    const std::vector<AgentPresenceState>& all = attached() ? known() : nobody;
    const JournalRead::One* newest = nullptr;
    for (const JournalRead::One& one : journal_.who)
        if (at_work(one.actor, props.actors) && !one.runs.empty() && (!newest || one.runs.back().id > newest->runs.back().id)) newest = &one;
    const auto found = newest ? std::ranges::find(all, newest->actor, &AgentPresenceState::actor) : all.end();
    const AgentPresenceState now = found != all.end() ? *found : state();
    node.name = said_of(now);
    Value value;
    value.set("actor", now.actor).set("asking", now.asking).set("taken_over", now.taken_over);
    if (now.note) value.set("says", now.note->text).set("hands_back", now.note->hands_back);
    if (now.now) value.set("node", now.now->path).set("action", now.now->action);
    Value::List steps;
    for (const PresenceStep& step : now.trail) steps.emplace_back(step.path);
    value.set("trail", Value(std::move(steps)));
    // Every actor at work (D-160): where, what, what it said, what it holds.
    Value::List agents;
    for (const AgentPresenceState& one : all) {
        Value::List held;
        for (const meng::agent::Claim& claim : one.claims) held.push_back(Value{}.set("node", claim.part).set("property", claim.property).set("intent", claim.intent));
        Value::List marks;
        for (const ParticipantMark& mark : one.marks) marks.emplace_back(mark_said(mark));
        Value agent = Value{}.set("actor", one.actor).set("hue", static_cast<std::int64_t>(one.hue)).set("claims", Value(std::move(held))).set("marks", Value(std::move(marks)));
        if (one.now) agent.set("node", one.now->path).set("action", one.now->action);
        if (one.note) agent.set("says", one.note->text);
        agents.push_back(std::move(agent));
    }
    value.set("agents", Value(std::move(agents)));
    node.value = std::move(value);
}

}  // namespace omui
