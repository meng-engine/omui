module omui.host.desktop;

import mlibs.compose;
import :system;

namespace omui::host {

WindowSystem* window_system() noexcept {
    const WindowService* const service = mlibs::compose::process().get(windows_slot);
    return service ? &service->system() : nullptr;
}

}  // namespace omui::host
