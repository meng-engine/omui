module omui.view;

import std;
import omui.core;

namespace omui {

namespace {

constexpr std::array<std::string_view, 4> state_names{"normal", "maximized", "minimized", "fullscreen"};

// What can be operated keeps the pointer: its actions other than reading.
bool operable(const spec::SemanticNode& n) {
    return std::ranges::any_of(n.actions, [](const spec::ActionDesc& a) { return a.effect != Effect::read; });
}

}  // namespace

std::string_view name(WindowState s) noexcept { return state_names[static_cast<std::size_t>(s)]; }

Window::Window()
    : state_name(signal(std::string("normal"))), is_active(signal(true)), is_closing(signal(false)), is_framework(signal(false)),
      is_transparent(signal(true)), is_shown(signal(true)), is_tiled(signal(false)),
      bar_room(signal(Value{}.set("start", 0.0).set("end", 0.0))), tools_changes(signal(0)) {}

void Window::attach(WindowHost* host, Verbs& verbs) {
    host_ = host;
    is_framework.set(host && host->framework_drawn());
    auto add = [&](std::string name, std::string summary, std::function<void(WindowHost&, const Value&)> fn) {
        if (verbs.find(name)) return;
        (void)verbs.add({name, std::move(summary), Effect::reversible, "", {}}, [this, fn = std::move(fn)](const Value& args) -> VerbResult {
            if (!host_) return std::unexpected(std::string("no window: the interface is not shown in one"));
            fn(*host_, args);
            return Value{};
        });
    };
    add("window.minimize", "Minimize the window", [](WindowHost& h, const Value&) { h.minimize(); });
    add("window.toggle_maximize", "Maximize the window, or restore it", [](WindowHost& h, const Value&) { h.toggle_maximize(); });
    add("window.fullscreen", "Show the window fullscreen ({\"on\": false} leaves it)", [](WindowHost& h, const Value& a) {
        h.set_fullscreen(a.get("on") ? a.get("on")->as_bool(true) : true);
    });
    add("window.close", "Close the window (the application may keep it to save first)", [](WindowHost& h, const Value&) { h.request_close(); });
    if (!verbs.find("window.menu"))
        (void)verbs.add({"window.menu", "Show the system's menu of the window at a point ({\"x\", \"y\"})", Effect::reversible, "",
                         {{"x", "number"}, {"y", "number"}}},
                        [this](const Value& args) -> VerbResult {
                            if (!host_) return std::unexpected(std::string("no window: the interface is not shown in one"));
                            const Value* x = args.get("x");
                            const Value* y = args.get("y");
                            if (!host_->show_menu({static_cast<float>(x ? x->as_double() : 0), static_cast<float>(y ? y->as_double() : 0)}))
                                return std::unexpected(std::string("this system has no menu of a window"));
                            return Value{};
                        });
    if (!verbs.find("window.frame"))
        (void)verbs.add({"window.frame", "Draw the window's frame in the interface ({\"framework\": true}) or have the system draw it",
                         Effect::reversible, "", {{"framework", "bool"}}},
                        [this](const Value& args) -> VerbResult {
                            if (!host_) return std::unexpected(std::string("no window: the interface is not shown in one"));
                            const bool on = args.get("framework") ? args.get("framework")->as_bool(true) : !host_->framework_drawn();
                            if (!host_->set_framework_drawn(on)) return std::unexpected(std::string("this window cannot change who draws its frame"));
                            is_framework.set(host_->framework_drawn());
                            return Value(host_->framework_drawn());
                        });
}

void Window::set_state(WindowState s) { state_name.set(std::string(name(s))); }
void Window::set_active(bool active) { is_active.set(active); }
void Window::set_closing(bool closing) { is_closing.set(closing); }
void Window::set_transparent(bool transparent) { is_transparent.set(transparent); }
void Window::set_shown(bool shown) {
    if (is_shown.peek() != shown) is_shown.set(shown);
}
void Window::set_tiled(bool tiled) {
    if (is_tiled.peek() != tiled) is_tiled.set(tiled);
}
void Window::set_tools(std::function<View()> build) {
    tools_ = std::move(build);
    tools_changes.set(tools_changes.peek() + 1);
}
void Window::set_bar_room(float start, float end) {
    Value next = Value{}.set("start", static_cast<double>(start)).set("end", static_cast<double>(end));
    if (bar_room.peek() != next) bar_room.set(std::move(next));
}

WindowState Window::state() const {
    const std::string s = state_name.peek();
    for (std::size_t i = 0; i < state_names.size(); ++i)
        if (state_names[i] == s) return static_cast<WindowState>(i);
    return WindowState::normal;
}
bool Window::active() const { return is_active.peek(); }
bool Window::closing() const { return is_closing.peek(); }
bool Window::framework_drawn() const { return is_framework.peek(); }
bool Window::transparent() const { return is_transparent.peek(); }
bool Window::shown() const { return is_shown.peek(); }
bool Window::tiled() const { return is_tiled.peek(); }
float Window::room_start() const {
    const Value* s = bar_room.get().get("start");
    return s ? static_cast<float>(s->as_double()) : 0.0f;
}
float Window::room_end() const {
    const Value* e = bar_room.get().get("end");
    return e ? static_cast<float>(e->as_double()) : 0.0f;
}

namespace {
thread_local Window* scoped = nullptr;
}

Window& window() {
    if (scoped) return *scoped;
    thread_local Window w;
    return w;
}

WindowScope::WindowScope(Window& window) noexcept : before_(std::exchange(scoped, &window)) {}
WindowScope::~WindowScope() { scoped = before_; }

bool window_drags_at(const Services& services, Point p) {
    // The runtime is the one implementation of Services (runtime.cppm).
    const Runtime& rt = static_cast<const Runtime&>(services);
    return window_area_at(rt, p, rt.size()) == WindowArea::drag;
}

std::vector<WindowPart> window_edges(Size size, float reach, float corner) {
    if (reach <= 0) return {};
    corner = std::max(corner, reach);
    const float right = size.width - reach, bottom = size.height - reach, far = size.width - corner, low = size.height - corner;
    const float side = corner - reach;
    using enum WindowArea;
    // A corner is two bands: along the edge above or beneath, and along the side.
    return {{resize_top_left, {0, 0, corner, reach}},       {resize_top_left, {0, reach, reach, side}},
            {resize_top_right, {far, 0, corner, reach}},    {resize_top_right, {right, reach, reach, side}},
            {resize_bottom_left, {0, bottom, corner, reach}}, {resize_bottom_left, {0, low, reach, side}},
            {resize_bottom_right, {far, bottom, corner, reach}}, {resize_bottom_right, {right, low, reach, side}},
            {resize_top, {corner, 0, far - corner, reach}}, {resize_bottom, {corner, bottom, far - corner, reach}},
            {resize_left, {0, corner, reach, low - corner}}, {resize_right, {right, corner, reach, low - corner}}};
}

namespace {

bool resizes(WindowArea a) { return a != WindowArea::client && a != WindowArea::drag; }

// From its left and top on, and to its right and bottom but for them: rectangles beside each other share no point.
bool holds(const Rect& r, Point p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.width && p.y < r.y + r.height; }

std::optional<WindowArea> part_at(std::span<const WindowPart> parts, Point p) {
    const auto found = std::ranges::find_if(parts, [&](const WindowPart& part) { return holds(part.rect, p); });
    return found == parts.end() ? std::nullopt : std::optional(found->area);
}

}  // namespace

WindowArea window_area_at(const Runtime& rt, Point p, Size size, float margin) {
    // From the deepest node out: whether something under the point can be
    // operated, is marked to drag, or is a frame that says what it is.
    bool operated = false, marked = false, framed = false;
    std::optional<WindowArea> frame;
    for (NodeId n = rt.hit_test(p); rt.valid(n) && !framed; n = rt.parent(n)) {
        const ComponentType& type = rt.type(n);
        if (type.window_parts) {
            framed = true;
            const Rect b = rt.bounds(n);
            frame = part_at(type.window_parts(rt.instance_of(n, type), {b.width, b.height}), {p.x - b.x, p.y - b.y});
            break;
        }
        if (!operated && operable(rt.semantic_node(n))) operated = true;
        if (!operated && rt.get(n, "window_area").as_string() == "drag") marked = true;
    }
    if (window().state() != WindowState::normal && frame && resizes(*frame)) frame = WindowArea::client;
    // A frame's edges resize, whatever reaches them; without a frame, the window's do.
    if (frame && resizes(*frame)) return *frame;
    if (!framed && window().state() == WindowState::normal)
        if (const auto edge = part_at(window_edges(size, margin, margin), p)) return *edge;
    if (operated) return WindowArea::client;
    if (frame) return *frame;
    return marked ? WindowArea::drag : WindowArea::client;
}

std::vector<WindowPart> window_parts(const Runtime& rt, Size size, float margin) {
    std::vector<WindowPart> parts;
    std::vector<Rect>       bars, kept;  // what may move the window, and what may be operated there
    bool                    framed = false;
    const auto each = [&](const auto& self, NodeId n, const auto& visit) -> void {
        visit(n);
        for (const NodeId child : rt.children(n)) self(self, child, visit);
    };
    each(each, rt.root(), [&](NodeId n) {
        const ComponentType& type = rt.type(n);
        if (type.window_parts && !framed) {
            framed = true;
            const Rect b = rt.bounds(n);
            for (WindowPart part : type.window_parts(rt.instance_of(n, type), {b.width, b.height})) {
                part.rect.x += b.x, part.rect.y += b.y;
                if (part.area == WindowArea::drag) bars.push_back(part.rect);
                else if (window().state() == WindowState::normal) parts.push_back(part);
            }
        }
        if (rt.get(n, "window_area").as_string() == "drag") bars.push_back(rt.bounds(n));
    });
    if (!framed && window().state() == WindowState::normal) parts = window_edges(size, margin, margin);
    if (bars.empty()) return parts;
    const auto meets = [](const Rect& a, const Rect& b) { return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height; };
    each(each, rt.root(), [&](NodeId n) {
        const Rect b = rt.bounds(n);
        if (std::ranges::any_of(bars, [&](const Rect& bar) { return meets(bar, b); }) && operable(rt.semantic_node(n))) kept.push_back(b);
    });
    // The lines all of these begin and end at cut the window into cells, each of which is one thing throughout: what it is,
    // its middle says. Cells of a row that move the window are one rectangle, and so are rows that are alike.
    std::vector<float> across{0, size.width}, down{0, size.height};
    const auto lines = [&](const Rect& r) { across.push_back(r.x), across.push_back(r.x + r.width), down.push_back(r.y), down.push_back(r.y + r.height); };
    for (const Rect& r : bars) lines(r);
    for (const Rect& r : kept) lines(r);
    for (const WindowPart& part : parts) lines(part.rect);
    for (auto* const cuts : {&across, &down}) {
        const float most = cuts == &across ? size.width : size.height;
        for (float& cut : *cuts) cut = std::clamp(cut, 0.0f, most);
        std::ranges::sort(*cuts);
        cuts->erase(std::ranges::unique(*cuts).begin(), cuts->end());
    }
    const auto resizing = static_cast<std::ptrdiff_t>(parts.size());
    for (std::size_t row = 0; row + 1 < down.size(); ++row) {
        const float top = down[row], height = down[row + 1] - top, middle = top + height / 2;
        std::optional<Rect> run;
        const auto ends = [&] {
            if (!run) return;
            const auto above = std::ranges::find_if(parts.begin() + resizing, parts.end(), [&](const WindowPart& part) {
                return part.rect.x == run->x && part.rect.width == run->width && part.rect.y + part.rect.height == run->y;
            });
            if (above != parts.end()) above->rect.height += run->height;
            else parts.push_back({WindowArea::drag, *run});
            run.reset();
        };
        for (std::size_t column = 0; column + 1 < across.size(); ++column) {
            const float left = across[column], width = across[column + 1] - left;
            const Point at{left + width / 2, middle};
            const bool  bar = std::ranges::any_of(bars, [&](const Rect& r) { return holds(r, at); });
            if (!bar || window_area_at(rt, at, size, margin) != WindowArea::drag) ends();
            else if (run) run->width += width;
            else run = Rect{left, top, width, height};
        }
        ends();
    }
    return parts;
}

}  // namespace omui
