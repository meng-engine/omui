# omui.host.desktop.cts

What a window system does for [`omui.host.desktop`](..)'s frame loop, as conformance cases (`mlibs.cts`). A provider of the slot `omui.host.desktop.windows` declares them in its own tests with its system and a person's hands upon it; what the hands cannot do is unsupported, never passed.

```cpp
import omui.host.desktop.cts;

namespace windows = omui::host::cts;
windows::declare({.system = my_system, .hands = {.points = …, .sees = …}}, {.subject = "my.host"});
```

| Case | What it holds |
|---|---|
| `window.open`, `.apart`, `.size`, `.state`, `.closes` | a window has a size, hears what is meant for it, says how it stands, and is closed by asking |
| `frame.whole`, `.rows`, `.last`, `.sized` | what is presented is what a person sees, pixel for pixel, whatever sizes were drawn before |
| `input.pointer`, `.wheel`, `.keys`, `.text` | places, buttons, double clicks, notches, keys by what is printed on them, text where it is wanted |
| `clipboard.own`, `.others` | what was copied is there, here and in another program |
| `loop.wakes` | a sleeping loop is woken by its time and by another thread |

Run by `omui.host.sdl3` (SDL's offscreen driver) and `omui.host.opensal` (osal's displays in memory).
