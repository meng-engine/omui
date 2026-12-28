// omui.app:running — one application that runs: its code behind its catalog, as a subject people and agents ask alike; its
// state kept in a file, there again at its next start. Whether it is alone in a program or one of many is that program's.
//
//     auto notes = omui::app::Running::start(manifest, directory, {.kept_in = data / "notes.state.json"});
//     session of (*notes)->subject() …
//     (*notes)->rests();        // at a safe point, now and then: what has come to rest is written
export module omui.app:running;

import std;
import meng.agent;
import meng.agent.control;
import mlibs.ops;
import openas;
import :manifest;
import :script;

export namespace omui::app {

// A catalog read at run time, owning what its entries' views look at.
struct OwnedCatalog {
    std::deque<std::string>                              words;
    std::deque<std::vector<meng::agent::control::Parameter>> parameters;
    std::deque<std::vector<std::string_view>>            lists;  // each operation's examples, each task's steps, what each rule applies to
    std::vector<meng::agent::control::CatalogEntry>      entries;
    std::string_view                                     about;
    std::vector<meng::agent::control::Task>              tasks;
    std::vector<meng::agent::control::Rule>              rules;

    explicit OwnedCatalog(const mlibs::ops::Catalog& catalog);
    OwnedCatalog(const OwnedCatalog&) = delete;
    OwnedCatalog& operator=(const OwnedCatalog&) = delete;
    // What it tells an agent that knows nothing of it (D-186): what it is, the tasks to begin with, its rules.
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept { return {.about = about, .tasks = tasks, .rules = rules}; }

private:
    std::string_view                  keep(std::string text);
    std::span<const std::string_view> keep(const std::vector<std::string>& texts);
};

// An application's operations, its catalogs' as one, each within the effects it declares. Error: why not.
[[nodiscard]] std::expected<mlibs::ops::Catalog, std::string> catalog_of(const Manifest& app, const std::filesystem::path& directory);

// The most an application's requests may do: the highest effect it declares.
[[nodiscard]] openas::Effect most_of(const Manifest& app) noexcept;
// A request answered at once as its code is told of it: `{"data":…}`, or `{"error":{"code","text"}}`.
[[nodiscard]] std::string answered_to(meng::agent::Session& session, std::string_view request);

struct RunOptions {
    ScriptLimits limits;  // its own budget lies within them
    // The most its requests may do now (none: `most_of`). What its code asks while it answers somebody's request is that
    // somebody's, by them, through the application, and no more than this.
    std::function<openas::Effect()> most;
    // How what it asks of its own is answered (its start, a facet of its design), as `answered_to` has it. None: it is refused.
    std::function<std::string(std::string_view request, openas::Effect most)> request;
    // Why an operation of this effect may not run here, and the ways out (openas's `next`, JSON); none: it may.
    struct Beyond {
        std::string why, next;
    };
    std::function<std::optional<Beyond>(std::string_view operation, openas::Effect effect)> beyond;
    std::function<void()>                           told;      // its state may be another
    std::function<void(double seconds, bool failed)> measured;  // each call of an operation
    // Its state: given to it as it starts (a reload's); else what this file keeps, where it is written as it comes to rest.
    std::optional<std::string> state;
    std::filesystem::path      kept_in;
    std::string                category = "omui.app";  // of its log and trace spans
};

class Running {
public:
    // Its code run and its operations served. Error: a catalog that does not read, an operation declared and not defined or
    // defined and not declared, what its code threw, a state given that it does not take.
    [[nodiscard]] static std::expected<std::unique_ptr<Running>, std::string> start(const Manifest& app, const std::filesystem::path& directory, RunOptions options);
    ~Running();
    Running(const Running&) = delete;
    Running& operator=(const Running&) = delete;

    [[nodiscard]] meng::agent::Subject& subject() noexcept;
    // Its state now, as JSON. Error: it keeps none (`state(save, restore)`), or what it threw.
    [[nodiscard]] bool keeps_state() const noexcept;
    [[nodiscard]] std::expected<std::string, std::string> state();
    [[nodiscard]] std::size_t memory() const;  // the bytes its runtime holds now

    // What it holds and its file has not.
    [[nodiscard]] bool unsaved() const;
    // Called now and then: written once two looks find it the same, so that a gesture is one write, when it ends.
    void rests();
    void save();  // written now

private:
    struct Impl;
    explicit Running(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace omui::app
