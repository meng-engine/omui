// omui.app:running (running.cppm).
module omui.app;

import std;
import meng.agent;
import meng.agent.control;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;
import mlibs.log;
import mlibs.ops;
import mlibs.trace;
import openas;

namespace omui::app {

namespace control = meng::agent::control;

std::string_view OwnedCatalog::keep(std::string text) { return words.emplace_back(std::move(text)); }
std::span<const std::string_view> OwnedCatalog::keep(const std::vector<std::string>& texts) {
    auto& list = lists.emplace_back();
    for (const std::string& text : texts) list.push_back(keep(text));
    return list;
}
OwnedCatalog::OwnedCatalog(const mlibs::ops::Catalog& catalog) {
    for (const mlibs::ops::Operation& operation : catalog.operations) {
        auto& parameter_list = parameters.emplace_back();
        for (const mlibs::ops::OpParameter& parameter : operation.parameters) {
            std::string values;
            for (const std::string& value : parameter.values) values += std::format("{}{}", values.empty() ? "" : " ", value);
            parameter_list.push_back({.name = keep(parameter.name), .type = keep(parameter.type), .doc = keep(parameter.doc), .optional = parameter.optional,
                                      .values = keep(std::move(values))});
        }
        std::string keywords;
        for (const std::string& keyword : operation.keywords) keywords += std::format("{}{}", keywords.empty() ? "" : " ", keyword);
        entries.push_back({.operation = {.name = keep(operation.name), .effect = openas::parse_effect(operation.effect).value_or(openas::Effect::external), .person = operation.person},
                           .summary = keep(operation.summary),
                           .parameters = parameter_list,
                           .result = keep(operation.result),
                           .undo = keep(operation.undo),
                           .undoable = operation.undoable,
                           .examples = keep(operation.examples),
                           .keywords = keep(std::move(keywords))});
    }
    about = keep(catalog.doc);
    for (const mlibs::ops::Task& task : catalog.tasks)
        tasks.push_back({.name = keep(task.name), .summary = keep(task.summary), .steps = keep(task.steps), .doc = keep(task.doc)});
    for (const mlibs::ops::Rule& rule : catalog.rules)
        rules.push_back({.name = keep(rule.name), .summary = keep(rule.summary), .why = keep(rule.why), .applies = keep(rule.applies), .check = keep(rule.check),
                         .bad = keep(rule.bad), .good = keep(rule.good)});
}
std::expected<mlibs::ops::Catalog, std::string> catalog_of(const Manifest& manifest, const std::filesystem::path& directory) {
    std::optional<mlibs::ops::Catalog> catalog;
    for (const std::string& file : manifest.catalogs) {
        auto read = mlibs::ops::read_catalog_file(directory / mcpplibs::os::fs::from_utf8(file));
        if (!read) {
            std::string said;
            for (const std::string& problem : read.error()) said += std::format("{}{}", said.empty() ? "" : "; ", problem);
            return std::unexpected(std::format("`{}`'s catalog {}: {}", manifest.name, file, said));
        }
        if (!catalog) catalog = std::move(*read);
        else std::ranges::move(read->operations, std::back_inserter(catalog->operations));
    }
    if (!catalog) return std::unexpected(std::format("`{}` has an entry but no catalog: its operations are declared in one (catalogs: [\"<product>.ops.xdef.ts\"])", manifest.name));
    for (const mlibs::ops::Operation& operation : catalog->operations)
        if (!std::ranges::contains(manifest.effects, operation.effect))
            return std::unexpected(std::format("`{}`'s operation `{}` is `{}`, which its manifest does not declare (effects: {}): an application does no more than it says",
                                    manifest.name, operation.name, operation.effect, [&] {
                                        std::string said;
                                        for (const std::string& effect : manifest.effects) said += std::format("{}{}", said.empty() ? "" : ", ", effect);
                                        return said.empty() ? std::string("none") : said;
                                    }()));
    return std::move(*catalog);
}

openas::Effect most_of(const Manifest& app) noexcept {
    openas::Effect most = openas::Effect::read;
    for (const std::string& effect : app.effects)
        if (const auto parsed = openas::parse_effect(effect)) most = std::max(most, *parsed);
    return most;
}
// Its answer is waited for a moment where it comes later.
std::string answered_to(meng::agent::Session& session, std::string_view request) {
    const meng::agent::Answered answered = meng::agent::answer_to(session, request, std::chrono::milliseconds(250));
    std::string data = "null";
    for (const std::string& record : std::views::reverse(answered.records)) {
        const auto read = mlibs::json::Document::parse(record, "record");
        if (!read) continue;
        const auto root = read->root();
        if (root["kind"].text() == "error")
            return std::format(R"({{"error":{{"code":{},"text":{}}}}})", meng::agent::json_text(root["code"].text().value_or("")), meng::agent::json_text(root["text"].text().value_or("")));
        if (root["kind"].text() == "data") data = root["data"].dump();
    }
    if (!answered.finished) return std::format(R"({{"error":{{"code":{},"text":"it was not answered within 250 ms"}}}})", meng::agent::json_text(openas::error_code::failed));
    return std::format(R"({{"data":{}}})", data);
}

namespace {

// Whose request its code asks another for: somebody's it is answering, or its own, of which its start and a facet of its
// design are (`reads`: such a facet only reads).
struct Asking {
    const meng::agent::Request* answering = nullptr;
    bool                        reads = false;
};

// Its operations as a subject: named as its catalog's product, each operation its code's. What it
// keeps (`state`) is its sources; what it designs (`design`) its structure and properties. Both facets are its own,
// inherited privately: reached through `design()` and `sources()`, which say whether it has them.
class ScriptSubject final : public meng::agent::Subject, private meng::agent::Design, private meng::agent::Sources {
public:
    ScriptSubject(std::string name, std::string app, const mlibs::ops::Catalog& catalog, std::unique_ptr<ScriptContext> script, std::shared_ptr<Asking> asking, const RunOptions& options)
        : name_(std::move(name)), app_(std::move(app)), catalog_(catalog), script_(std::move(script)), asking_(std::move(asking)), options_(options), keeps_(script_->keeps_state()), designs_(script_->designs()) {}
    std::string_view name() const noexcept override { return name_; }
    std::string_view interface_name() const noexcept override { return "omui.app@1"; }
    [[nodiscard]] std::size_t memory() const { return script_->memory(); }
    [[nodiscard]] ScriptContext& script() noexcept { return *script_; }
    meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override { return catalog_.entries; }
    control::Guide guide() const noexcept override { return catalog_.guide(); }
    // Its state's hash: worked out again only after something may have changed it (an operation, a restore), not
    // each time it is asked (a window asks a few times a second).
    std::uint64_t state_hash() const override {
        if (!keeps_) return 0;
        if (!hashed_) {
            const auto saved = script_->save();
            hashed_ = saved ? mlibs::hash::Fnv1a{}.str(*saved).value() : 0;
        }
        return *hashed_;
    }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        const Timed timed(options_, operation, answer);
        const auto entry = std::ranges::find(catalog_.entries, operation, [](const control::CatalogEntry& each) { return each.operation.name; });
        const openas::Effect effect = entry == catalog_.entries.end() ? openas::Effect::external : entry->operation.effect;
        if (const auto beyond = options_.beyond ? options_.beyond(operation, effect) : std::nullopt)
            return answer.fail(openas::error_code::refused, beyond->why, openas::exit_code::failed, beyond->next);
        hashed_.reset();
        auto result = [&] {
            const Asking before = std::exchange(*asking_, {.answering = &request, .reads = false});
            auto called = script_->call(operation, request.document ? request.document->root().dump() : std::string("{}"));
            *asking_ = before;
            return called;
        }();
        if (options_.told) options_.told();
        if (!result) return answer.fail(openas::error_code::failed, std::format("`{}` threw: {}", operation, result.error()));
        // What it changed, and the request that takes it back, as it says them.
        if (auto said = mlibs::json::Document::parse(*result, "answer"); said && said->root().is_object()) {
            const auto root = said->root();
            for (const auto& change : root["changed"].items())
                answer.changed(change["at"].text().value_or(""), change["property"].text().value_or(""), change["kind"].text().value_or("set"),
                               change["value"] ? change["value"].dump() : std::string());
            if (root["undo"].is_object() || root["undo"].is_array()) {
                if (root["changed"].size() == 0) answer.changed("", "", "set");
                answer.undo(root["undo"].dump());
            }
        }
        answer.data(*result);
        answer.result();
    }
    meng::agent::Design* design() noexcept override { return keeps_ || designs_ ? this : nullptr; }

    // Its design (meng.agent.design@1): its catalog; its state as its sources; its structure and properties.
    meng::agent::Facets facets() const noexcept override {
        return {.sources = keeps_, .operations = true, .structure = designs_, .properties = designs_, .preview = false, .time = false};
    }
    meng::agent::Sources* sources() noexcept override { return keeps_ ? this : nullptr; }
    std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override {
        auto said = asked("children", address);
        if (!said) return std::unexpected(said.error());
        std::vector<meng::agent::DesignNode> out;
        for (const auto& node : said->root().items())
            out.push_back({.address = node["address"].text().value_or(""), .kind = node["kind"].text().value_or(""), .label = node["label"].text().value_or(""),
                           .children = static_cast<std::size_t>(node["children"].integer().value_or(0))});
        return out;
    }
    std::vector<meng::agent::NodeKind> kinds() const override {
        std::vector<meng::agent::NodeKind> out;
        if (!designs_) return out;
        auto said = const_cast<ScriptSubject*>(this)->asked("kinds", "");
        if (!said) return out;
        const auto request = [](const mlibs::json::Node& node) { return node.is_object() ? node.dump() : std::string(); };
        for (const auto& kind : said->root().items())
            out.push_back({.kind = kind["kind"].text().value_or(""), .summary = kind["summary"].text().value_or(""), .insert = request(kind["insert"]),
                           .remove = request(kind["remove"]), .move = request(kind["move"]), .duplicate = request(kind["duplicate"])});
        return out;
    }
    std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override {
        auto said = asked("properties", address);
        if (!said) return std::unexpected(said.error());
        std::vector<meng::agent::DesignProperty> out;
        for (const auto& property : said->root().items()) {
            std::string words;  // of `values`, the contract's list
            for (const auto& word : property["values"].items()) words += (words.empty() ? "" : " ") + word.text().value_or("");
            const std::string type = property["type"].text().value_or("json");
            const auto parsed = meng::agent::parse_value_type(type);
            if (!parsed) return std::unexpected(std::format("`{}`'s property `{}` is of the type `{}`, which meng.agent.design@1 has not", address,
                                                            property["name"].text().value_or(""), type));
            out.push_back({.name = property["name"].text().value_or(""),
                           .type = *parsed,
                           .value = property["value"] ? property["value"].dump() : std::string("null"),
                           .values = std::move(words),
                           .unit = property["unit"].text().value_or(""),
                           .minimum = property["minimum"].number(),
                           .maximum = property["maximum"].number(),
                           .animatable = property["animatable"].boolean().value_or(false),
                           .optional = property["optional"].boolean().value_or(false),
                           .write = property["write"].is_object() ? property["write"].dump() : std::string(),
                           .computed = {},
                           .fallback = property["fallback"] ? property["fallback"].dump() : std::string()});
        }
        return out;
    }

    // Its state as one text, `<name>.state.json`: what a design's history and an undo put back.
    std::map<std::string, std::string> texts() override {
        std::map<std::string, std::string> out;
        if (auto saved = script_->save()) out.emplace(state_path(), std::move(*saved));
        return out;
    }
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override {
        const auto found = texts.find(state_path());
        if (found == texts.end()) return std::unexpected(std::format("`{}`'s sources are one text, {}", app_, state_path()));
        hashed_.reset();
        if (auto restored = script_->restore(found->second); !restored) return std::unexpected(std::format("`{}` could not take its state back: {}", app_, restored.error()));
        if (options_.told) options_.told();
        return std::string(R"({"state":"restored"})");
    }
    std::string state() override {
        auto saved = script_->save();
        return saved ? std::format("{:016x}", mlibs::hash::Fnv1a{}.str(*saved).value()) : std::string();
    }

    // A call of an operation, measured, and a trace span.
    struct Timed {
        Timed(const RunOptions& options, std::string_view operation, const meng::agent::Answer& answer)
            : options(options), answer(answer), span(mlibs::trace::intern(operation), mlibs::trace::intern(options.category)), began(std::chrono::steady_clock::now()) {}
        ~Timed() {
            if (options.measured) options.measured(std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(), answer.finished() && !answer.code().empty());
        }
        Timed(const Timed&) = delete;
        Timed& operator=(const Timed&) = delete;
        const RunOptions&                     options;
        const meng::agent::Answer&            answer;
        mlibs::trace::Span                    span;
        std::chrono::steady_clock::time_point began;
    };

private:
    std::string state_path() const { return std::format("{}.state.json", app_); }
    // A facet of its design asked of its code, with an address: what it answered, read.
    std::expected<mlibs::json::Document, std::string> asked(std::string_view facet, std::string_view address) {
        if (!designs_) return std::unexpected(std::format("`{}` has no design: design({{ children, properties }}) gives it", app_));
        const Asking before = std::exchange(*asking_, {.answering = nullptr, .reads = true});
        auto said = script_->design(facet, meng::agent::json_text(address));
        *asking_ = before;
        if (!said) return std::unexpected(std::format("`{}`'s {}: {}", app_, facet, said.error()));
        auto read = mlibs::json::Document::parse(*said, std::string(facet));
        if (!read) return std::unexpected(std::format("`{}`'s {} gave no JSON: {}", app_, facet, read.error().message));
        if (!read->root().is_array()) return std::unexpected(std::format("`{}`'s {} gives a list", app_, facet));
        return std::move(*read);
    }

    std::string                    name_, app_;
    OwnedCatalog                   catalog_;
    std::unique_ptr<ScriptContext> script_;
    std::shared_ptr<Asking>        asking_;
    const RunOptions&              options_;
    bool keeps_ = false, designs_ = false;
    mutable std::optional<std::uint64_t> hashed_;
};

}  // namespace

struct Running::Impl {
    std::string                    name;
    RunOptions                     options;
    std::unique_ptr<ScriptSubject> subject;
    std::uint64_t                  written = 0, resting = 0;  // its state as its file has it, and as the last look found it (hashes)
};

Running::Running(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Running::~Running() = default;

std::expected<std::unique_ptr<Running>, std::string> Running::start(const Manifest& app, const std::filesystem::path& directory, RunOptions options) {
    auto catalog = catalog_of(app, directory);
    if (!catalog) return std::unexpected(std::move(catalog.error()));
    auto impl = std::make_unique<Impl>(app.name, std::move(options));
    RunOptions& run = impl->options;
    // Its own budget, where it declares one, within the host's limits.
    if (app.time_budget.count() > 0) run.limits.time = std::min(run.limits.time, app.time_budget);
    if (app.memory_budget > 0) run.limits.memory_bytes = std::min(run.limits.memory_bytes, app.memory_budget);
    const auto asking = std::make_shared<Asking>();
    auto script = ScriptContext::open(
        directory / mcpplibs::os::fs::from_utf8(app.entry),
        [asking, held = impl.get(), declared = most_of(app)](std::string_view request) {
            const openas::Effect most = held->options.most ? held->options.most() : declared;
            if (asking->answering && asking->answering->delegate) {
                const auto theirs = asking->answering->delegate({.by = openas::short_form(openas::Actor{openas::Kind::program, held->name, {}}), .most = most});
                return answered_to(*theirs, request);
            }
            if (!held->options.request) return std::string(R"({"error":{"code":"refused","text":"nothing here answers what an application asks of its own"}})");
            return held->options.request(request, asking->reads ? openas::Effect::read : most);
        },
        run.limits);
    if (!script) return std::unexpected(std::format("`{}`: {}", app.name, script.error()));
    const auto defined = (*script)->operations();
    for (const mlibs::ops::Operation& operation : catalog->operations)
        if (!std::ranges::contains(defined, operation.name))
            return std::unexpected(std::format("`{}` declares `{}` and its code does not define it: operation(\"{}\", …) in {}", app.name, operation.name, operation.name, app.entry));
    for (const std::string& name : defined)
        if (std::ranges::none_of(catalog->operations, [&](const mlibs::ops::Operation& operation) { return operation.name == name; }))
            return std::unexpected(std::format("`{}` defines `{}` and its catalog does not declare it: what an application serves is declared first", app.name, name));
    impl->subject = std::make_unique<ScriptSubject>(catalog->product.empty() ? app.name : catalog->product, app.name, *catalog, std::move(*script), asking, run);
    ScriptContext& code = impl->subject->script();
    if (code.keeps_state()) {
        if (run.state) {
            if (auto restored = code.restore(*run.state); !restored) return std::unexpected(std::format("`{}` could not take its state back after the reload: {}", app.name, restored.error()));
            run.state.reset();
        } else if (!run.kept_in.empty()) {
            if (const auto text = mcpplibs::os::fs::read(run.kept_in))
                if (auto restored = code.restore(std::string(*text)); !restored) {
                    // Not its state any more (another version of it wrote it): put aside, nothing of it lost.
                    std::error_code error;
                    const auto      aside = std::filesystem::path(run.kept_in).replace_extension(".refused.json");
                    std::filesystem::rename(mcpplibs::os::fs::extended(run.kept_in), mcpplibs::os::fs::extended(aside), error);
                    mlibs::log::log(mlibs::log::Level::warning, run.category,
                                    std::format("begins anew: the state kept of it is not one it reads ({}), put aside as {}", restored.error(), mcpplibs::os::fs::utf8(aside.filename())), std::source_location::current());
                }
            impl->written = impl->resting = impl->subject->state_hash();
        }
    }
    return std::unique_ptr<Running>(new Running(std::move(impl)));
}

meng::agent::Subject& Running::subject() noexcept { return *impl_->subject; }
bool                  Running::keeps_state() const noexcept { return impl_->subject->script().keeps_state(); }
std::expected<std::string, std::string> Running::state() {
    if (!keeps_state()) return std::unexpected(std::format("`{}` keeps no state: state(save, restore)", impl_->name));
    return impl_->subject->script().save();
}
std::size_t Running::memory() const { return impl_->subject->memory(); }

bool Running::unsaved() const { return !impl_->options.kept_in.empty() && keeps_state() && impl_->subject->state_hash() != impl_->written; }
void Running::rests() {
    if (!unsaved()) return;
    const std::uint64_t now = impl_->subject->state_hash();
    if (std::exchange(impl_->resting, now) == now) save();
}
void Running::save() {
    if (!unsaved()) return;
    const auto      text = state();
    std::error_code error;
    std::filesystem::create_directories(mcpplibs::os::fs::extended(impl_->options.kept_in.parent_path()), error);
    if (text && mcpplibs::os::fs::write_atomic(impl_->options.kept_in, *text)) impl_->written = impl_->subject->state_hash();
}

}  // namespace omui::app
