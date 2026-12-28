// Web pages in WKWebView (omui.host.sdl3:system's `open_web_pages`), for macOS alone: the
// system's own web view, made and placed in the window's content view and
// spoken to through mcpplibs.os's Objective-C runtime — no SDK header. What a
// page is now (its address, title, loading, history) is read each turn of the
// loop and told where it changed.
module omui.host.sdl3;

import std;
import omui.core;
import omui.view;
import mcpplibs.os;
import omui.host.desktop;
import :system;

namespace omui::host::sdl3 {

namespace objc = mcpplibs::os::macos::objc;

namespace {

// NSRect as AppKit lays it out (CGFloat is double on 64-bit).
struct NativeRect {
    double x, y, width, height;
};

struct Page {
    objc::id                             view;
    WebPage                              told;
    std::function<void(const WebPage&)> changed;
};

std::string text_of(void* string) { return string ? objc::utf8(string) : std::string(); }

}  // namespace

class NativePages final : public WebPages {
public:
    explicit NativePages(void* window) : window_(objc::id::borrow(window)) {}
    ~NativePages() override {
        const objc::autorelease_pool pool;
        for (auto& [number, page] : open_) objc::send(page.view, "removeFromSuperview");
    }
    std::uint64_t open(std::string_view url, std::function<void(const WebPage&)> changed) override;
    void place(std::uint64_t page, Rect bounds, bool shown, float height) override;
    bool command(std::uint64_t page, std::string_view what, std::string_view argument) override;
    void close(std::uint64_t page) override;
    void poll() override;

private:
    objc::id                      window_;
    std::map<std::uint64_t, Page> open_;
    std::uint64_t                 next_ = 1;
};

std::unique_ptr<WebPages> open_web_pages(void* system_window) {
    if (!system_window || !objc::available() || !objc::load_framework("WebKit") || !objc::class_named("WKWebView")) return nullptr;
    return std::make_unique<NativePages>(system_window);
}

std::uint64_t NativePages::open(std::string_view url, std::function<void(const WebPage&)> changed) {
    const objc::autorelease_pool pool;
    void* content = objc::send<void*>(window_, "contentView");
    if (!content) return 0;
    const objc::id configuration = objc::id::adopt(objc::send<void*>(objc::class_named("WKWebViewConfiguration"), "new"));
    void* allocated = objc::send<void*>(objc::class_named("WKWebView"), "alloc");
    const objc::id view = objc::id::adopt(objc::send<void*>(allocated, "initWithFrame:configuration:", NativeRect{0, 0, 1, 1}, configuration.raw()));
    if (!view) return 0;
    objc::send(view, "setHidden:", static_cast<signed char>(1));  // shown once placed
    objc::send(content, "addSubview:", view.raw());
    const std::uint64_t number = next_++;
    open_.emplace(number, Page{view, {.url = std::string(url)}, std::move(changed)});
    (void)command(number, "navigate", url);
    return number;
}

void NativePages::place(std::uint64_t page, Rect bounds, bool shown, float height) {
    const auto found = open_.find(page);
    if (found == open_.end()) return;
    const objc::autorelease_pool pool;
    // AppKit's content view counts from the bottom left (in points: the interface's logical pixels); the
    // interface from the top left. The window's height is the host's (no struct comes back from a message:
    // on x86-64 that would need objc_msgSend_stret).
    const NativeRect frame{bounds.x, static_cast<double>(height) - bounds.y - bounds.height, bounds.width, bounds.height};
    objc::send(found->second.view, "setFrame:", frame);
    objc::send(found->second.view, "setHidden:", static_cast<signed char>(shown ? 0 : 1));
}

bool NativePages::command(std::uint64_t page, std::string_view what, std::string_view argument) {
    const auto found = open_.find(page);
    if (found == open_.end()) return false;
    const objc::autorelease_pool pool;
    const objc::id& view = found->second.view;
    if (what == "navigate") {
        void* address = objc::send<void*>(objc::class_named("NSURL"), "URLWithString:", objc::string(argument).raw());
        if (!address) return false;
        void* request = objc::send<void*>(objc::class_named("NSURLRequest"), "requestWithURL:", address);
        return objc::send<void*>(view, "loadRequest:", request) != nullptr;
    }
    if (what == "back") return objc::send<void*>(view, "goBack") != nullptr;
    if (what == "forward") return objc::send<void*>(view, "goForward") != nullptr;
    if (what == "reload") return objc::send<void*>(view, "reload") != nullptr;
    return false;
}

void NativePages::close(std::uint64_t page) {
    const auto found = open_.find(page);
    if (found == open_.end()) return;
    const objc::autorelease_pool pool;
    objc::send(found->second.view, "removeFromSuperview");
    open_.erase(found);
}

void NativePages::poll() {
    const objc::autorelease_pool pool;
    for (auto& [number, page] : open_) {
        WebPage now;
        void* address = objc::send<void*>(page.view, "URL");
        now.url = address ? text_of(objc::send<void*>(address, "absoluteString")) : page.told.url;
        now.title = text_of(objc::send<void*>(page.view, "title"));
        now.loading = objc::send<signed char>(page.view, "isLoading") != 0;
        now.can_go_back = objc::send<signed char>(page.view, "canGoBack") != 0;
        now.can_go_forward = objc::send<signed char>(page.view, "canGoForward") != 0;
        if (now.url == page.told.url && now.title == page.told.title && now.loading == page.told.loading && now.can_go_back == page.told.can_go_back &&
            now.can_go_forward == page.told.can_go_forward)
            continue;
        page.told = now;
        if (page.changed) page.changed(now);
    }
}

}  // namespace omui::host::sdl3
