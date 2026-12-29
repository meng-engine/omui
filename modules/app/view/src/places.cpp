// omui.app.view:places (places.cppm).
module omui.app.view;

import std;
import meng.agent;
import meng.agent.control;
import mcpplibs.os;
import mlibs.quote;
import omui.core;
import omui.view;
import omui.viewdoc;
import openas;
import omui.app;

namespace omui::app {

std::vector<Placed> views_of(const Manifest& app) {
    std::vector<Placed> out;
    for (const auto& one : app.windows) out.push_back({"windows", one.id, one.view});
    for (const auto& one : app.cards) out.push_back({"cards", one.id, one.view});
    for (const auto& one : app.editors) out.push_back({"studio/editors", one.id, one.view});
    for (const auto& one : app.widgets) out.push_back({"studio/widgets", one.type, one.view});
    if (!app.bar.empty()) out.push_back({"studio/bar", app.name, app.bar});
    for (const auto& one : app.desk) out.push_back({std::format("desk/{}", one.place), one.id, one.view});
    return out;
}

struct Places::State {
    struct Shown {
        std::string               app;
        Placed                    view;
        omui::Signal<std::string> document = omui::signal(std::string{});
    };
    omui::Runtime& runtime;
    Apps&          apps;
    PlacesOptions  options;
    std::vector<std::unique_ptr<Shown>>                                shown;
    std::map<std::string, omui::Signal<omui::Value>, std::less<>>      own;    // each one's state
    std::map<std::string, std::string, std::less<>>                    verbs;  // their operations as verbs: whose
    omui::Signal<std::uint64_t>                                        another = omui::signal<std::uint64_t>(0);
    bool                                                               stale = false, looks = false;

    std::vector<Placed> here(const Manifest& app) const {
        auto out = views_of(app);
        if (!options.which.empty()) std::erase_if(out, [&](const Placed& one) { return !std::ranges::contains(options.which, one.place); });
        return out;
    }
    void trouble(std::string what) const {
        if (options.trouble) options.trouble(std::move(what));
    }
    omui::Signal<omui::Value> own_of(std::string_view app) {
        auto found = own.find(app);
        if (found == own.end()) found = own.emplace(std::string(app), omui::signal<omui::Value>(omui::Value{omui::Value::Map{}})).first;
        return found->second;
    }
    void says(std::string_view app) {
        const auto saved = apps.state_of(app);
        if (!saved) return;
        auto value = omui::parse_json(*saved);
        if (auto signal = own_of(app); value && signal.peek() != *value) signal.set(std::move(*value));
    }
    omui::viewdoc::PlacedOptions given_to(const std::string& app, const std::string& file) {
        return {.load = {.file = file, .provide = [this, app](std::string_view name) -> std::optional<omui::Signal<omui::Value>> {
                             if (name == "own") return own_of(app);
                             return options.gives ? options.gives(name) : std::nullopt;
                         }},
                .slots = {},
                .needs = {},
                .models = options.models,
                .refused = [this, app, file](const std::vector<omui::viewdoc::Diagnostic>& what) { trouble(std::format("`{}`: {}", app, said_of(what, file))); }};
    }
    omui::VerbResult asks(const std::string& operation, const omui::Value& args) {
        const std::string given = args.map() ? args.json() : std::string("{}");
        const std::string request = given.size() > 2 ? std::format(R"({{"op":{},{})", mlibs::quote::json(operation), given.substr(1)) : std::format(R"({{"op":{}}})", mlibs::quote::json(operation));
        const auto answered = options.asks ? options.asks(request) : [&] {
            meng::agent::SubjectSession person(apps.subjects(), {.actor = {openas::Kind::person, {}, {}}});
            return meng::agent::answer_to(person, request);
        }();
        for (const auto& line : answered.records) {
            const auto record = omui::parse_json(line);
            if (!record || !record->get("kind")) continue;
            if (record->get("kind")->as_string() == "error") return std::unexpected(omui::Failure(std::string(record->get("text") ? record->get("text")->as_string() : std::string_view("it was not done"))));
            if (record->get("kind")->as_string() == "data" && record->get("data")) return *record->get("data");
        }
        return omui::Value{};
    }
    // Looked after until nothing is awaited and all is kept.
    static void looks_after(const std::shared_ptr<State>& state, double seconds) {
        if (!state->options.keeps || std::exchange(state->looks, true)) return;
        state->runtime.ambient_after(omui::seconds(seconds), [held = std::weak_ptr(state)] {
            const auto state = held.lock();
            if (!state) return;
            state->looks = false;
            const bool awaited = state->apps.poll();
            if (awaited || state->apps.unsaved() > 0) looks_after(state, awaited ? 0.05 : 0.5);
        });
    }
    // The operations of those that are here, as what a person's hand on a view asks for.
    void give_verbs() {
        std::map<std::string, std::string, std::less<>> now;
        for (meng::agent::Subject* const subject : apps.subjects())
            for (const auto& entry : subject->operations()) {
                const std::string name(entry.operation.name);
                now.emplace(name, std::string(subject->name()));
                if (verbs.contains(name)) continue;
                omui::VerbDesc what = omui::verb_of(entry);
                what.person = true;
                if (const auto added = runtime.verbs().add(std::move(what), [this, name](const omui::Value& args) { return asks(name, args); }); !added) now.erase(name), trouble(added.error().text());
            }
        for (const auto& [name, whose] : verbs)
            if (!now.contains(name)) runtime.verbs().remove(name);
        verbs = std::move(now);
    }
};

Places::Places(omui::Runtime& runtime, Apps& apps, PlacesOptions options) : state_(std::make_shared<State>(runtime, apps, std::move(options))) {
    // Another than what stands here: put in place at the next frame, once whoever changes it is done.
    apps.on_apps([this, held = std::weak_ptr(state_)] {
        const auto state = held.lock();
        if (!state || std::exchange(state->stale, true)) return;
        state->runtime.queue().post([this, held] {
            if (const auto state = held.lock()) state->stale = false, stand(), State::looks_after(state, 0.05);
        });
    });
    apps.on_state_of([held = std::weak_ptr(state_)](std::string_view app) {
        if (const auto state = held.lock()) state->says(app), State::looks_after(state, 0.5);
    });
    stand();
    State::looks_after(state_, 0.05);
}
Places::~Places() {
    if (state_->options.keeps) state_->apps.save();
    for (const auto& [name, whose] : state_->verbs) state_->runtime.verbs().remove(name);
}

void Places::stand() {
    State& state = *state_;
    speak(state.apps);
    state.give_verbs();
    std::vector<std::unique_ptr<State::Shown>> now;
    bool other = false;
    for (const Apps::One& each : state.apps.apps()) {
        if (!each.runs) continue;
        const std::string& name = each.app->name;
        state.says(name);
        for (const Placed& view : state.here(*each.app)) {
            const auto was = std::ranges::find_if(state.shown, [&](const auto& one) { return one && one->app == name && one->view == view; });
            auto text = read_view(each.directory / mcpplibs::os::fs::from_utf8(view.file));
            if (!text) {
                state.trouble(std::format("`{}`: {}", name, text.error()));
                continue;
            }
            if (was == state.shown.end()) other = true;
            auto one = was != state.shown.end() ? std::move(*was) : std::make_unique<State::Shown>(name, view);
            if (one->document.peek() != *text) one->document.set(*std::move(text));
            now.push_back(std::move(one));
        }
    }
    other = other || std::ranges::any_of(state.shown, [](const auto& one) { return one != nullptr; });
    const auto gone = std::exchange(state.shown, std::move(now));
    if (other) state.another.set(state.another.peek() + 1);
}

std::expected<void, std::string> Places::shows(const Manifest& app, const std::filesystem::path& directory) {
    for (const Placed& view : state_->here(app)) {
        const auto text = read_view(directory / mcpplibs::os::fs::from_utf8(view.file));
        if (!text) return std::unexpected(text.error());
        // (A verb of its own is known once it runs, which it does by now.)
        state_->give_verbs();
        if (const auto wrong = omui::viewdoc::not_placeable(*text, state_->given_to(app.name, view.file), &state_->runtime.verbs()); !wrong.empty())
            return std::unexpected(said_of(wrong, view.file));
    }
    return {};
}

bool Places::stands(std::string_view place, std::string_view id) const {
    return !id.empty() && std::ranges::any_of(state_->shown, [&](const auto& one) { return one->view.place == place && one->view.id == id; });
}
std::vector<omui::Element> Places::at(std::string_view place, std::string_view id) {
    (void)state_->another.get();
    return omui::untracked([&] {
        std::vector<omui::Element> out;
        for (const auto& each : state_->shown)
            if (each->view.place == place && (id.empty() || each->view.id == id)) out.push_back(omui::viewdoc::placed(each->document, state_->given_to(each->app, each->view.file)));
        return out;
    });
}

}  // namespace omui::app
