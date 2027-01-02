// The service over AccessKit: nodes as AccessKit's, the platform's requests
// as the mirror's, and the platform service of this build (native.cppm).
module omui.accessibility.bridge;

import std;
import mlibs.error;
import omui.core;
import mlibs.trace;
import mcpplibs.mwrap.accesskit;
import openmui.accesskit;
import omui.accessibility;
import :native;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::Log;
}

namespace omui::accessibility {

namespace {

constexpr Log log_{"accessibility"};

// The whole tree as one update (any thread).
accesskit_tree_update* whole(const Mirror& mirror, const AdapterOptions& options, float s) {
    const std::uint64_t root = mirror.root();
    accesskit_tree_update* u = accesskit_tree_update_with_capacity_and_focus(mirror.size(), mirror.focus());
    bool has_root = false;
    mirror.each([&](const accesskit::Node& d) {
        has_root = has_root || d.key == root;
        accesskit_tree_update_push_node(u, d.key, accesskit::made(d, s, d.key == root));
    });
    if (!has_root) {  // nothing read yet: the window alone
        accesskit_tree_update_free(u);
        constexpr std::uint64_t window = 1;
        u = accesskit_tree_update_with_focus(window);
        accesskit_tree_update_push_node(u, window, accesskit_node_new(ACCESSKIT_ROLE_WINDOW));
        accesskit_tree_update_set_tree_info(u, accesskit_tree_info_new(window));
        return u;
    }
    accesskit_tree_info* t = accesskit_tree_info_new(root);
    accesskit_tree_info_set_toolkit_name_with_length(t, options.toolkit.data(), options.toolkit.size());
    accesskit_tree_info_set_toolkit_version_with_length(t, options.toolkit_version.data(), options.toolkit_version.size());
    accesskit_tree_update_set_tree_info(u, t);
    return u;
}

struct AccessKitSession final : Session {
    Mirror&                 mirror;
    AdapterOptions          options;
    native::Service*        service = nullptr;
    std::atomic<float>      scale{1};
    std::atomic<bool>       active_now{false};
    Mirror::Changes         pending;   // what `update` tells the platform
    bool                    rescaled = false;


    // Everything (any thread).
    accesskit_tree_update* full() const { return whole(mirror, options, scale.load()); }

    // What changed (the runtime's thread, inside `update`).
    accesskit_tree_update* changes() {
        const float s = scale.load();
        const std::uint64_t root = mirror.root();
        const std::uint64_t focus = pending.focus ? pending.focus : mirror.focus();
        accesskit_tree_update* u = accesskit_tree_update_with_capacity_and_focus(pending.nodes.size() + 1, focus);
        bool root_sent = false;
        for (const accesskit::Node& d : pending.nodes) {
            root_sent = root_sent || d.key == root;
            accesskit_tree_update_push_node(u, d.key, accesskit::made(d, s, d.key == root));
        }
        if (rescaled && !root_sent)
            mirror.each([&](const accesskit::Node& d) {
                if (d.key == root) accesskit_tree_update_push_node(u, d.key, accesskit::made(d, s, true));
            });
        rescaled = false;
        return u;
    }

    static accesskit_tree_update* on_activate(void* self) {
        auto* impl = static_cast<AccessKitSession*>(self);
        impl->active_now = true;
        log_.info("assistive technology asked for the tree ({})", native::name());
        // The mirror as last refreshed (nothing was read while none listened): the runtime's thread, woken, tells what
        // changed since at once — an application at rest draws no frame of its own.
        impl->mirror.wake();
        return impl->full();
    }
    static accesskit_tree_update* on_update(void* self) { return static_cast<AccessKitSession*>(self)->changes(); }
    static void on_deactivate(void* self) {
        static_cast<AccessKitSession*>(self)->active_now = false;
        log_.info("assistive technology let the tree go");
    }
    static void on_action(accesskit_action_request* request, void* self) {
        auto* impl = static_cast<AccessKitSession*>(self);
        accesskit::Request asked = accesskit::request_of(*request);
        accesskit_action_request_free(request);
        impl->mirror.queue(std::move(asked));
    }

    explicit AccessKitSession(Mirror& m, AdapterOptions o) : mirror(m), options(std::move(o)), scale(options.scale) {}
    ~AccessKitSession() override { native::close(service); }

    void update() override {
        mlibs::trace::Span span("accessibility.update", "accessibility");
        // No assistive technology listening: nothing read, nothing told. Refreshing the mirror is the work (the tree's
        // differences, a long list's items among them: 10,000 rows scrolling fell from 60 to 32 frames a second, C1);
        // it waits — the activation reads the whole mirror, and the first frame after it tells what changed meanwhile.
        if (!active_now.load()) return;  // the activation's whole tree carries the scale as it is then
        pending = mirror.refresh();
        if (pending.empty() && !rescaled) return;
        native::update(service, &AccessKitSession::on_update, this);
        pending = {};
    }
    void window_focus(bool focused) override { native::focus(service, focused); }
    void set_scale(float to) override {
        if (scale.exchange(to) != to) rescaled = true;
    }
    void window_bounds(Rect outer, Rect inner) override {
        const double s = scale.load();
        auto rect = [s](Rect r) { return accesskit_rect{r.x * s, r.y * s, (r.x + r.width) * s, (r.y + r.height) * s}; };
        native::bounds(service, rect(outer), rect(inner));
    }
    [[nodiscard]] bool active() const noexcept override { return active_now.load(); }
};

std::expected<std::unique_ptr<Session>, Failure> attach(Mirror& mirror, void* window, const AdapterOptions& options) {
    mlibs::trace::Span span("accessibility.attach", "accessibility");
    auto session = std::make_unique<AccessKitSession>(mirror, options);
    (void)mirror.refresh();  // the activation that may come at once reads it
    native::Handlers h{&AccessKitSession::on_activate, &AccessKitSession::on_action, &AccessKitSession::on_deactivate, session.get()};
    auto opened = native::open(window, h);
    if (!opened) return std::unexpected(Failure{mlibs::error::Kind::failed, std::move(opened.error())});
    session->service = *opened;
    log_.info("serving {} nodes to {}", mirror.size(), native::name());
    return std::unique_ptr<Session>(std::move(session));
}

std::string debug_text(const Mirror& mirror, const AdapterOptions& options) {
    accesskit_tree_update* u = whole(mirror, options, options.scale);
    char* text = accesskit_tree_update_debug(u);
    std::string out = text ? text : "";
    accesskit_string_free(text);
    accesskit_tree_update_free(u);
    return out;
}

}  // namespace

}  // namespace omui::accessibility

namespace omui::accessibility::bridge {

// Made when installed, not when the program starts: a table initialised at start-up would name `attach`
// from the program's initialisers, and the linker would keep AccessKit in a program that never installs it.
void install() {
    static const Service accesskit_service{native::name(), &attach};
    omui::accessibility::install(accesskit_service);
}

std::string debug(const Mirror& mirror, const AdapterOptions& options) { return debug_text(mirror, options); }

}  // namespace omui::accessibility::bridge
