// The system's services by mpal (:system's `services_slot`): the notifications, the choice of files, and the person's
// appearance as the desktop's portal says it. In the program where the feature `services` is.
module omui.host.desktop;

import std;
import mcpplibs.mpal;
import mcpplibs.os;
import mlibs.compose;
import mlibs.log;
import omui.core;
import omui.view;
import :system;

namespace omui::host {

using mlibs::log::debug;
using mlibs::log::info;
using mlibs::log::warn;

namespace {

// A file choice as mpal asks the system for it.
mcpplibs::mpal::Pick pick_of(const Runtime::FileChoice& choice) {
    mcpplibs::mpal::Pick asked;
    asked.kind = choice.kind == Runtime::FileChoice::Kind::save     ? mcpplibs::mpal::Pick::Kind::save
                 : choice.kind == Runtime::FileChoice::Kind::folder ? mcpplibs::mpal::Pick::Kind::folder
                                                                    : mcpplibs::mpal::Pick::Kind::open;
    asked.title = choice.title;
    asked.many = choice.many;
    asked.start = choice.start;
    asked.name = choice.name;
    for (const Runtime::FileFilter& filter : choice.filters) {
        mcpplibs::mpal::Filter made{.name = filter.name, .extensions = {}};
        for (const auto part : std::views::split(std::string_view(filter.pattern), ';'))
            if (const std::string_view extension(part.begin(), part.end()); !extension.empty() && extension != "*") made.extensions.emplace_back(extension);
        asked.filters.push_back(std::move(made));
    }
    return asked;
}

// The system's notifications (mpal) and the person's answers: shown from the
// interface's thread, heard on a thread of its own over a second connection
// (a read waits there, never in a frame); a pressed notice's callback is run
// there, and posts its verb to the interface.
class NativeNotices {
public:
    // None where the system has no notification service.
    static std::unique_ptr<NativeNotices> open() {
        auto shower = mcpplibs::mpal::Notifier::open();
        if (!shower) {
            info("desktop: system notifications: {} (drawn instead)", shower.error().text);
            return nullptr;
        }
        auto notices = std::make_unique<NativeNotices>();
        notices->shower_.emplace(std::move(*shower));
        notices->listener_ = std::jthread([raw = notices.get()](std::stop_token stop) { raw->hear(stop); });
        return notices;
    }

    bool show(std::string_view application, const Runtime::Notice& notice, std::function<void()> pressed) {
        mcpplibs::mpal::Notification shown{.application = std::string(application), .title = notice.title, .body = notice.body};
        // "default": the notice itself, clicked.
        if (!notice.verb.empty()) shown.actions = {{"default", notice.title}};
        auto id = shower_->show(shown);
        if (!id) return false;
        if (!notice.verb.empty()) {
            const std::scoped_lock lock(mutex_);
            pressed_[*id] = std::move(pressed);
        }
        return true;
    }

private:
    // Waits for answers as long as the host lives (no wakeups while none comes, C1): stopping it wakes the wait.
    void hear(std::stop_token stop) {
        auto listener = mcpplibs::mpal::Notifier::listen();
        if (!listener) return;
        const std::stop_callback woken(stop, [&listener] { listener->stop(); });
        while (!stop.stop_requested()) {
            auto answer = listener->next(std::chrono::hours(24));
            if (!answer) return;  // the bus gone
            if (!*answer) continue;
            std::function<void()> pressed;
            {
                const std::scoped_lock lock(mutex_);
                const auto found = pressed_.find((*answer)->id);
                if (found == pressed_.end()) continue;  // not one of ours
                if ((*answer)->kind == mcpplibs::mpal::Answer::Kind::chosen) pressed = found->second;
                else pressed_.erase(found);
            }
            if (pressed) pressed();  // (posted: the queue wakes the loop)
        }
    }

    std::optional<mcpplibs::mpal::Notifier>                    shower_;
    std::mutex                                       mutex_;
    std::map<std::uint32_t, std::function<void()>>   pressed_;
    std::jthread                                     listener_;  // last: stopped first
};

// The person's appearance and motion as the system says them (mpal: Linux's desktop portal), read on a thread of its
// own from the host's start — beside the fonts, the runtime and the window, off the first frame's path — and listened
// to there while the window lives: one wait, no wakeups while nothing changes. A change wakes the loop, which takes it
// between frames. None where mpal has no backend (Windows and macOS: SDL says the appearance there).
class Preferences final : public AppearanceWatch {
public:
    static std::unique_ptr<Preferences> start(std::function<void()> wake) {
        if constexpr (mcpplibs::os::is_linux) {
            auto preferences = std::make_unique<Preferences>();
            preferences->state_->wake = std::move(wake);
            preferences->listener_ = std::thread([state = preferences->state_] { listen(state); });
            return preferences;
        }
        return nullptr;
    }

    // The first reading, waited for at most `wait`; none when it has not come (taken later, when it does) or could
    // not be read.
    std::optional<Appearance> first(std::chrono::milliseconds wait) override {
        std::unique_lock lock(state_->mutex);
        if (!state_->read.wait_for(lock, wait, [&] { return state_->done; })) {
            state_->late = true;
            return std::nullopt;
        }
        state_->fresh = false;
        return said();
    }

    // What the system said since it was last taken (none: nothing new).
    std::optional<Appearance> take() override {
        if (!state_->fresh.load(std::memory_order_acquire)) return std::nullopt;
        const std::scoped_lock lock(state_->mutex);
        state_->fresh = false;
        return said();
    }

    ~Preferences() override {
        bool done = false;
        {
            const std::scoped_lock lock(state_->mutex);
            state_->stopping = true;
            state_->wake = nullptr;
            if (state_->watch) state_->watch->stop();
            done = state_->done;
        }
        // Still reaching the bus (its connection, its reading): it ends by itself once it has, holding its own state.
        if (done) listener_.join();
        else listener_.detach();
    }

private:
    [[nodiscard]] std::optional<Appearance> said() const {
        if (!state_->latest) return std::nullopt;
        return Appearance{.dark = state_->latest->dark, .reduce_motion = state_->latest->reduce_motion};
    }
    struct State {
        std::mutex                                 mutex;
        std::condition_variable                    read;
        bool                                       done = false;  // the first reading came, or could not be read
        bool                                       late = false;  // it came after the window opened: the loop is woken
        bool                                       stopping = false;
        std::optional<mcpplibs::mpal::Preferences> latest;
        std::atomic<bool>                          fresh{false};  // `latest` not taken yet
        std::function<void()>                      wake;
        mcpplibs::mpal::PreferenceWatch*           watch = nullptr;  // while it listens: stopped from the host
    };

    static void listen(const std::shared_ptr<State>& state) {
        auto watch = mcpplibs::mpal::PreferenceWatch::open();
        std::function<void()> wake;
        {
            const std::scoped_lock lock(state->mutex);
            state->done = true;
            if (state->stopping) return;
            if (watch) {
                state->latest = watch->now();
                state->fresh = true;
                state->watch = &*watch;
                if (state->late) wake = state->wake;
            } else {
                debug("desktop: the system's appearance is not read ({}): light, full motion", watch.error().text);
            }
        }
        state->read.notify_all();
        if (!watch) return;
        if (wake) wake();
        while (true) {
            auto changed = watch->next(std::chrono::hours(24));
            {
                const std::scoped_lock lock(state->mutex);
                if (state->stopping || !changed) {
                    if (!changed && !state->stopping) debug("desktop: the system's appearance is no longer heard ({})", changed.error().text);
                    state->watch = nullptr;
                    return;
                }
                if (!*changed) continue;
                state->latest = **changed;
                state->fresh = true;
                wake = state->wake;
            }
            if (wake) wake();
        }
    }

    std::shared_ptr<State> state_ = std::make_shared<State>();
    std::thread            listener_;
};

class MpalServices final : public SystemServices {
public:
    std::unique_ptr<AppearanceWatch> appearance(std::function<void()> wake) override { return Preferences::start(std::move(wake)); }

    bool notify(std::string_view application, const Runtime::Notice& notice, std::function<void()> pressed) override {
        if (!notices_) notices_ = NativeNotices::open();  // opened when the first is shown
        return *notices_ && (*notices_)->show(application, notice, std::move(pressed));
    }

    // The desktop's portal, the person answering on a thread of its own.
    bool choose_files(const Runtime::FileChoice& choice, Runtime::FilesChosen chosen) override {
        if (!mcpplibs::mpal::can_pick()) return false;
        std::thread([asked = pick_of(choice), chosen = std::move(chosen)] {
            auto picked = mcpplibs::mpal::pick(asked);
            if (!picked) warn("desktop: choosing files: {}", picked.error().text);
            std::vector<Runtime::ChosenFile> files;
            if (picked) for (auto& path : *picked) files.emplace_back(std::move(path));
            chosen(std::move(files));  // (posted: the queue wakes the loop)
        }).detach();
        return true;
    }

private:
    std::optional<std::unique_ptr<NativeNotices>> notices_;
};

}  // namespace

void install_system_services() {
    static const SystemService service{.name = "mpal", .open = +[]() -> std::unique_ptr<SystemServices> { return std::make_unique<MpalServices>(); }};
    mlibs::compose::Composition& composition = mlibs::compose::process();
    if (composition.get(services_slot) == &service) return;
    (void)composition.install(services_slot, service, service.name);
}

}  // namespace omui::host
