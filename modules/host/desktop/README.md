# omui.host.desktop

omui in windows: the frame loop, several windows each with a runtime, a device, accessibility and an agent endpoint of its own. Which system has the windows is a provider's.

```cpp
import omui.host.desktop;
import omui.host.sdl3;

int main() {
    omui::host::sdl3::install();   // omui.sdk does it for an application
    omui::Desktop desktop({.title = "Notes", .app = "org.example.notes"});
    desktop.mount("main", notes());
    return desktop.run();
}
```

- **Windows**: `open_window`, `detach` a region into a window of its own and `attach` it back, its node addresses kept.
- **Who draws**: the CPU for the first frames and at rest, a device when a window's frames need one ([gpu](../sdl3/gpu)). `DesktopOptions::renderer` insists on either.
- **While a window is resized** the device draws and the window's own framebuffer shows the frames: a swapchain is made anew at every size (16–460 ms each, measured under X11 on a desktop). Claimed again 400 ms after the last size.
- **The frame**: the system's, or the interface's own with the system still moving, resizing and closing it.
- **The loop** sleeps until an event, a timer, an agent's request or work posted from another thread.

| Slot (mlibs.compose) | What a provider is |
|---|---|
| `omui.host.desktop.windows` | `host::WindowSystem`: windows, input, the clipboard; the CPU's frames shown. [omui.host.sdl3](../sdl3), [omui.host.opensal](../opensal); held to [one suite](cts) |
| `omui.host.desktop.services` | `host::SystemServices`: notifications, a choice of files, the person's appearance. mcpplibs.mpal (experimental), by the feature `services` |
| `omui.host.desktop.gpu` | `GpuService`: a device for a window and the renderer on it |

A system leaves out what it has not: each answer of the ports' base classes says "not here", and the loop goes on. In depth: [docs/hosts.md](../../../docs/hosts.md).
