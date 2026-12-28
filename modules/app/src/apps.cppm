// omui.app:apps — applications that run: one alone in a program, or the many of an interface. Who shows them (omui.app.view)
// asks this and knows no more of whose they are.
export module omui.app:apps;

import std;
import meng.agent;
import :manifest;
import :running;

export namespace omui::app {

class Apps {
public:
    virtual ~Apps() = default;
    struct One {
        const Manifest*       app = nullptr;
        std::filesystem::path directory;
        bool                  runs = false;  // one that does not has its words and its views still, for who designs them
    };
    [[nodiscard]] virtual std::vector<One>                          apps() const = 0;  // in the order they are shown
    [[nodiscard]] virtual std::vector<meng::agent::Subject*>        subjects() = 0;
    [[nodiscard]] virtual std::expected<std::string, std::string>   state_of(std::string_view app) const = 0;  // as JSON
    // Told when others run, or one of them is another; when one's state may be. Kept for its life.
    virtual void on_apps(std::function<void()> told) = 0;
    virtual void on_state_of(std::function<void(std::string_view app)> told) = 0;
    // At a safe point: what has come is heard and what has come to rest is kept. Whether an answer is awaited: again soon.
    virtual bool                      poll() = 0;
    [[nodiscard]] virtual std::size_t unsaved() const = 0;
    virtual void                      save() = 0;
};

// One application alone.
class Alone final : public Apps {
public:
    // Read from its directory and started; `kept_in`: the directory of a person's own where its state is kept (none: it is not).
    [[nodiscard]] static std::expected<std::unique_ptr<Alone>, std::string> start(const std::filesystem::path& directory, std::filesystem::path kept_in = {});
    [[nodiscard]] const Manifest& app() const noexcept { return app_; }
    // Its files read again: its code and views as they are now, its state kept. Error: why it runs as it was.
    std::expected<void, std::string> reload();

    std::vector<One>                        apps() const override { return {{&app_, directory_, true}}; }
    std::vector<meng::agent::Subject*>      subjects() override;
    std::expected<std::string, std::string> state_of(std::string_view app) const override;
    void                                    on_apps(std::function<void()> told) override { changed_.push_back(std::move(told)); }
    void                                    on_state_of(std::function<void(std::string_view)> told) override { state_.push_back(std::move(told)); }
    bool                                    poll() override;
    std::size_t                             unsaved() const override { return runs_ && runs_->unsaved() ? 1 : 0; }
    void                                    save() override;

private:
    Alone() = default;
    [[nodiscard]] std::expected<std::unique_ptr<Running>, std::string> run(const Manifest& app, std::optional<std::string> state);
    Manifest                                           app_;
    std::filesystem::path                              directory_, kept_in_;
    std::unique_ptr<Running>                           runs_;  // none: it has views and no code
    std::vector<std::function<void()>>                 changed_;
    std::vector<std::function<void(std::string_view)>> state_;
};

}  // namespace omui::app
