// omui.host.sdl3 — SDL3 as omui.host.desktop's window system: windows, the display's scale, mouse, touch, wheel, keyboard,
// text and input methods, gamepads, the clipboard, cursors, the tray; the CPU's frames shown in the window's own
// framebuffer or by SDL's renderer, and a window a device claims (omui.host.sdl3.gpu).
//
//     omui::host::sdl3::install();   // once, before a host is made (omui.sdk does)
//     omui::Desktop desktop({.title = "Notes", .app = "org.example.notes"});
export module omui.host.sdl3;

import omui.host.desktop;

export namespace omui::host::sdl3 {

// Installs SDL's windows in the process's composition.
void install();

}  // namespace omui::host::sdl3
