# omui.host.sdl3

SDL3 as [omui.host.desktop](../desktop)'s window system: windows, input, input methods, gamepads, the clipboard, cursors, the tray, web pages (macOS), and the CPU's frames shown in the window's own framebuffer or by SDL's renderer.

```cpp
import omui.host.desktop;
import omui.host.sdl3;

omui::host::sdl3::install();   // once, before a host is made (omui.sdk's feature `windows`)
```

Features that leave something out: `no-gamepad-hidapi`, `software-present`. SDL's headers are in `src/native/sdl.cpp` alone; what a window asks of a system beyond SDL is in `src/native/system_frame.cpp`. [gpu](gpu) draws in its windows by SDL_GPU. The tests run the desktop host on SDL's offscreen driver and read back what the window shows.

Limits: Linux X11 is run on a machine; Wayland, Windows and macOS are written to their documented interfaces, and what is unverified there is marked in [docs/status.md](../../../docs/status.md).
