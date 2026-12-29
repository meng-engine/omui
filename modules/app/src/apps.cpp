// omui.app:apps (apps.cppm).
module omui.app;

import std;
import meng.agent;
import mcpplibs.os;

namespace omui::app {

std::expected<std::unique_ptr<Alone>, std::string> Alone::start(const std::filesystem::path& directory, std::filesystem::path kept_in) {
    const auto file = manifest_in(directory);
    if (!file) return std::unexpected(file.error());
    auto app = load_manifest(*file);
    if (!app) return std::unexpected(to_text(app.error()));
    // What needs others is one among them.
    if (!app->requirements.empty()) return std::unexpected(std::format("`{}` needs `{}` beside it: it runs in a program that has both", app->name, app->requirements.front().name));
    if (app->tier == Tier::service) return std::unexpected(std::format("`{}` is a program of its own (`{}`), which another application asks", app->name, app->entry));
    std::unique_ptr<Alone> out(new Alone);
    out->app_ = std::move(*app), out->directory_ = directory, out->kept_in_ = std::move(kept_in);
    if (auto runs = out->run(out->app_, {})) out->runs_ = std::move(*runs);
    else return std::unexpected(std::move(runs.error()));
    return out;
}

std::expected<std::unique_ptr<Running>, std::string> Alone::run(const Manifest& app, std::optional<std::string> state) {
    if (app.entry.empty()) return nullptr;
    return Running::start(app, directory_, {.limits = {}, .most = {}, .request = {}, .beyond = {},
                                            .told = [this] {
                                                for (const auto& told : state_) told(app_.name);
                                            },
                                            .measured = {}, .state = std::move(state),
                                            .kept_in = kept_in_.empty() ? std::filesystem::path{} : kept_in_ / mcpplibs::os::fs::from_utf8(app.name + ".state.json")});
}

std::expected<void, std::string> Alone::reload() {
    const auto file = manifest_in(directory_);
    if (!file) return std::unexpected(file.error());
    auto app = load_manifest(*file);
    if (!app) return std::unexpected(to_text(app.error()));
    std::optional<std::string> state;
    if (runs_ && runs_->keeps_state())
        if (auto now = runs_->state()) state = std::move(*now);
    auto runs = run(*app, std::move(state));
    if (!runs) return std::unexpected(std::move(runs.error()));
    app_ = std::move(*app), runs_ = std::move(*runs);
    for (const auto& told : changed_) told();
    return {};
}

std::vector<meng::agent::Subject*> Alone::subjects() { return runs_ ? std::vector<meng::agent::Subject*>{&runs_->subject()} : std::vector<meng::agent::Subject*>{}; }
std::expected<std::string, std::string> Alone::state_of(std::string_view app) const {
    if (app != app_.name || !runs_) return std::unexpected(std::format("`{}` keeps no state here", app));
    return runs_->state();
}
bool Alone::poll() {
    if (runs_) runs_->rests();
    return false;
}
void Alone::save() {
    if (runs_) runs_->save();
}

}  // namespace omui::app
