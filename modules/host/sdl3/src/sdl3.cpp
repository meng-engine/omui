module omui.host.sdl3;

import mlibs.compose;
import omui.host.desktop;
import :system;

namespace omui::host::sdl3 {

void install() {
    static const WindowService service{.name = "sdl3", .system = +[]() -> WindowSystem& { return sdl(); }};
    mlibs::compose::Composition& composition = mlibs::compose::process();
    if (composition.get(windows_slot) == &service) return;
    (void)composition.install(windows_slot, service, service.name);
}

}  // namespace omui::host::sdl3
