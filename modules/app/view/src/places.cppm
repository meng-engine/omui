// omui.app.view:places — what stands at a program's places: the views its applications have for them, each read, checked
// against what it is given, put in place, and read again when its application is another, what it keeps staying.
//
//     Places places(runtime, apps, {.gives = …, .models = {"windows"}, .asks = …});
//     omui::dynamic([&] { return places.at("desk/notices"); })      // another when what stands there is
//
// A view shows what it is given and asks for what a person does, and does nothing else: it is given the program's signals
// by their names, and `own`, what its application's `state` says now; what it asks are operations — its application's, by the
// person's own hand, and those the program made verbs. What a person sees of an application an agent reads from its state,
// and what a person can do an agent can ask.
export module omui.app.view:places;

import std;
import meng.agent;
import omui.core;
import omui.view;
import omui.viewdoc;
import omui.app;

export namespace omui::app {

// A view an application has: where it stands (`windows`, `cards`; a product's under its name: `desk/notices`,
// `studio/bar`), by which name (a widget's is the type it shows), and its file.
struct Placed {
    std::string place, id, file;
    bool operator==(const Placed&) const = default;
};
[[nodiscard]] std::vector<Placed> views_of(const Manifest& app);

struct PlacesOptions {
    std::vector<std::string> which;  // the places it has (none said: every one)
    // The program's signals, by name (none: it has no such one).
    std::function<std::optional<omui::Signal<omui::Value>>(std::string_view name)> gives;
    std::vector<std::string> models;  // the lists it has
    // One request of the person's, of an application's operation: through the program's session, where it has one. None: asked
    // of the application's subject by a session of the person's own.
    std::function<meng::agent::Answered(std::string_view request)> asks;
    std::function<void(std::string what)> trouble;  // what did not go well, a line
    // The applications are looked after from here, once what they hold is another: their state kept, their programs heard
    // (Apps::poll). A program with several of these over one host says so of one.
    bool keeps = true;
};

class Places {
public:
    // Both outlive it.
    Places(omui::Runtime& runtime, Apps& apps, PlacesOptions options);
    ~Places();
    Places(const Places&) = delete;
    Places& operator=(const Places&) = delete;

    // What stands at a place, in the applications' order; `id`: that view alone. Read in what draws it, it is read again when
    // another view stands there.
    [[nodiscard]] std::vector<omui::Element> at(std::string_view place, std::string_view id = {});
    [[nodiscard]] bool stands(std::string_view place, std::string_view id) const;
    // Whether every view of an application would stand here: it reads, and names nothing that is not given.
    [[nodiscard]] std::expected<void, std::string> shows(const Manifest& app, const std::filesystem::path& directory);
    // What stands is what the applications are now. Done by itself at the next frame after one is another.
    void stand();

private:
    struct State;
    std::shared_ptr<State> state_;
};

}  // namespace omui::app
