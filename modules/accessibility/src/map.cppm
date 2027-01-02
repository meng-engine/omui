// omui.accessibility:map — the semantic tree as assistive technology reads
// it, without a platform: what changed since it was last read, where each
// node lies, a text field's lines, and the actions a screen reader asks for,
// performed on the tree.
//
// What a node is to it is the specification's (`omui::accesskit::describe`,
// spec S-19), and so is what a request means (`act_of`, S-20). Here is what
// only a running program knows: the root is the window, named as the window
// is; a node's place in its parent; a text field's laid-out lines, its caret
// and its selection.
//
// Requests arrive from the platform's threads: they are queued and performed
// on the runtime's thread by `serve`, as the person's own input (an actor of
// kind person, not remote: an assistive device is the person's hands, so what
// would ask a pointer for its answer is answered as a click answers it).
export module omui.accessibility:map;

import std;
import omui.core;
import omui.view;
import omui.semantic;

export namespace omui::accessibility {

struct MirrorOptions {
    std::string name;  // the window's name (its title); empty: the application's
};

// The tree as the platform was last told it, kept for adapters: their
// activation may come on another thread, and reads it under `lock`.
class Mirror {
public:
    explicit Mirror(Runtime& runtime, MirrorOptions options = {});

    // Reads what changed since the last call (on the runtime's thread):
    // the nodes to send, which also hold every node whose children changed.
    // Empty when nothing did.
    struct Changes {
        std::vector<accesskit::Node> nodes;
        std::uint64_t     focus = 0;
        bool              focus_moved = false;
        [[nodiscard]] bool empty() const noexcept { return nodes.empty() && !focus_moved; }
    };
    Changes refresh();
    void    rename(std::string name);

    // The whole tree (for an adapter's activation; any thread).
    void each(const std::function<void(const accesskit::Node&)>& fn) const;
    [[nodiscard]] std::uint64_t root() const noexcept { return root_; }
    [[nodiscard]] std::uint64_t focus() const;
    [[nodiscard]] std::size_t   size() const;
    [[nodiscard]] std::optional<std::string> id_of(std::uint64_t key) const;

    // A request from any thread; `wake`, if set, is called after it waits.
    void queue(accesskit::Request request);
    void set_wake(std::function<void()> wake);
    // Wakes the runtime's thread (any thread): an adapter whose platform began listening has it tell what changed.
    void wake() const;
    // The waiting requests, performed (on the runtime's thread). Answers
    // what each answered, in order.
    std::vector<Envelope> serve();
    // One request, now.
    Envelope perform(const accesskit::Request& request);
    [[nodiscard]] std::size_t waiting() const;

    [[nodiscard]] semantic::Tree& tree() noexcept { return tree_; }

private:
    accesskit::Node root_node(const spec::SemanticNode* app) const;
    // A text field's runs and selection, as the runtime has them laid out:
    // `node` gets its runs as children and its selection; the runs go to
    // `out` when they changed (or always, `force`). Under the lock.
    void text_of(const std::string& id, accesskit::Node& node, std::vector<accesskit::Node>& out, bool force);
    // A node's window bounds as its place in its parent (`origin`) and its own box, and its scroll offset if it
    // scrolls its content; `id` a node's, or an item's under one. Under the lock.
    void place(std::string_view id, accesskit::Node& node, const std::optional<spec::Rect>& window);
    // Where a node with these window bounds is in the nearest ancestor with bounds (in its content).
    [[nodiscard]] spec::Point origin_of(std::uint64_t key, const spec::Rect& window) const;
    struct Text {
        std::vector<accesskit::Node> runs;
        std::optional<accesskit::TextSelection> selection;
    };
    std::unordered_map<std::uint64_t, Text>             texts_;    // by the field's key
    std::unordered_map<std::uint64_t, std::pair<std::uint64_t, std::size_t>> run_of_;  // a run: its field, its first grapheme

    semantic::Tree                                      tree_;
    MirrorOptions                                       options_;
    std::uint64_t                                       root_ = 0;
    std::string                                         app_id_;  // the semantic root ("app")
    mutable std::mutex                                  mutex_;
    std::unordered_map<std::uint64_t, accesskit::Node>             nodes_;
    std::unordered_map<std::uint64_t, std::string>      ids_;
    std::unordered_map<std::uint64_t, spec::Point>      scrollers_;  // the scroll containers told, by key: their offset
    std::unordered_map<std::uint64_t, spec::Rect>       window_;     // each node's bounds in the window, as stated
    std::unordered_map<std::uint64_t, std::uint64_t>    parent_;     // each node's parent, by key
    std::uint64_t                                       focus_ = 0;
    std::vector<accesskit::Request>                                requests_;
    std::function<void()>                               wake_;
};

}  // namespace omui::accessibility
