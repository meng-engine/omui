// An application by its own description, alone in this program (player.cppm's `Described`), by omui.app.
module omui.entry.player;

import std;
import mcpplibs.os;
import meng.agent;
import omui.app.view;
import omui.core;
import omui.player;
import omui.view;

namespace omui {

namespace os = mcpplibs::os;

namespace {

class Alone final : public Described {
public:
    Alone(std::unique_ptr<app::Alone> runs, std::filesystem::path directory) : runs_(std::move(runs)), directory_(std::move(directory)) {
        const app::Manifest&    says = runs_->app();
        const app::WindowPlace& window = says.windows.front();
        id_ = window.id, document_ = app::makes_view(directory_ / os::fs::from_utf8(window.view));
        const auto languages = system_locales();
        shown_.id = says.name, shown_.title = app::title_of(says, languages.empty() ? std::string{} : languages.front().language);
        shown_.size = {static_cast<float>(window.width), static_cast<float>(window.height)}, shown_.base = directory_;
        if (!document_) shown_.scripts.push_back({.lang = {}, .entry = os::fs::from_utf8(window.view)});
    }
    const player::Manifest& manifest() const noexcept override { return shown_; }
    bool                    documents() const noexcept override { return document_; }
    // The view fills the window, whose ground is the theme's.
    View view() override {
        constexpr auto whole = mlibs::layout::Length::percent(100);
        auto           view = dynamic([this] { return places_ ? places_->at("windows", id_) : std::vector<Element>{}; });
        return column({.width = whole, .height = whole, .background = "background"}, {std::move(view.prop("grow", Prop<float>(1.0f)))});
    }
    void begins(Runtime& runtime, bool development) override {
        for (meng::agent::Subject* const subject : runs_->subjects()) runtime.add_subject(*subject);
        served_ = runs_->subjects();
        if (document_)
            places_.emplace(runtime, *runs_, app::PlacesOptions{.which = {"windows"}, .gives = {}, .models = {}, .asks = {}, .trouble = [](std::string wrong) { std::println(std::cerr, "{}", wrong); }});
        if (development) files_ = seen(), looks(runtime);
    }
    void ends(Runtime& runtime) override {
        for (meng::agent::Subject* const subject : served_) runtime.remove_subject(*subject);
        served_.clear();
        if (!places_) runs_->save();
        places_.reset();
    }

private:
    // Its files as they are now, by when each was written.
    std::map<std::filesystem::path, std::filesystem::file_time_type> seen() const {
        std::map<std::filesystem::path, std::filesystem::file_time_type> out;
        std::error_code error;
        for (std::filesystem::recursive_directory_iterator each(os::fs::extended(directory_), error), end; !error && each != end; each.increment(error)) {
            if (os::fs::utf8(each->path().filename()).starts_with('.')) {
                each.disable_recursion_pending();
                continue;
            }
            if (std::error_code none; each->is_regular_file(none)) out.emplace(each->path(), each->last_write_time(none));
        }
        return out;
    }
    // Read again a moment after it was written, what it holds staying; one that does not run leaves it as it was, and says why.
    void looks(Runtime& runtime) {
        runtime.ambient_after(seconds(0.1), [this, &runtime] {
            if (auto now = seen(); now != files_) {
                files_ = std::move(now);
                for (meng::agent::Subject* const subject : std::exchange(served_, {})) runtime.remove_subject(*subject);
                if (const auto read = runs_->reload(); !read) std::println(std::cerr, "{}", read.error());
                served_ = runs_->subjects();
                for (meng::agent::Subject* const subject : served_) runtime.add_subject(*subject);
            }
            looks(runtime);
        });
    }

    std::unique_ptr<app::Alone>        runs_;
    std::filesystem::path              directory_;
    std::string                        id_;
    bool                               document_ = true;
    player::Manifest                   shown_;
    std::optional<app::Places>         places_;
    std::vector<meng::agent::Subject*> served_;
    std::map<std::filesystem::path, std::filesystem::file_time_type> files_;
};

}  // namespace

std::filesystem::path described_at(const std::filesystem::path& named) {
    std::error_code error;
    const auto in = [&](const std::filesystem::path& directory) { return app::manifest_in(directory).value_or(std::filesystem::path{}); };
    if (app::is_manifest(named)) return named;
    if (!named.empty()) return std::filesystem::is_directory(os::fs::extended(named), error) ? in(named) : std::filesystem::path{};
    // A package's own, beside its program; else the one here, where no mcpp.toml says otherwise.
    if (const auto image = os::env::image())
        if (const auto carried = in(image->parent_path() / "app"); !carried.empty()) return carried;
    return std::filesystem::exists("mcpp.toml", error) ? std::filesystem::path{} : in(".");
}

std::expected<std::unique_ptr<Described>, std::string> describe(const std::filesystem::path& file) {
    const auto directory = std::filesystem::absolute(file).parent_path();
    auto       runs = app::Alone::start(directory, app::own_places().state);
    if (!runs) return std::unexpected(std::move(runs.error()));
    if ((*runs)->app().windows.empty())
        return std::unexpected(std::format("`{}` has no window of its own (`places: {{ windows: [{{ id: \"{}\", view: \"…\" }}] }}`): it stands in another program", (*runs)->app().name, (*runs)->app().name));
    return std::make_unique<Alone>(std::move(*runs), directory);
}

}  // namespace omui
