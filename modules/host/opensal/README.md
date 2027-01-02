# omui.host.opensal

Windows through [opensal](https://github.com/openlifa/opensal), as [`omui.host.desktop`](../desktop)'s window system: a program's windows, input, text and clipboard over one connection, with no window system's library linked. An application upon a desktop that speaks opensal has its windows by it, and so has one that is an ok image, the same file on several systems.

```cpp
import omui.host.opensal;

omui::host::opensal::install();   // before a host is made
```

| | |
|---|---|
| Who shows the windows | The provider `OPENSAL` names: a path (`local:<path>`: a desktop that runs), a program; without it the program `osal` beside this one or on `PATH`, which is started. In a program that shows them itself: `shown_by` |
| Frames | Drawn by the CPU into memory both sides map. The next is drawn once the last was seen, which the provider says at the display's refresh |
| A frame of the interface's own | The provider is told the window's parts as rectangles, and moves and resizes it by itself |
| The clipboard | Asked of who copied, for an act of the person's |
| Files | Chosen by a person in what the provider shows, or dropped on a window: a name and what the file holds, never where it lies |
| Whose a window is | The application's identity (`DesktopOptions::app`) goes with each |
| A desktop that is started anew | The windows are opened again there, with the picture they had; one that does not come within 15 s, or that ended the program with a reason, closes them |
| The person's appearance | Dark, and less motion, as the provider says them (`omui.host.desktop.services`) |

It is held to the window system's slot by [`omui.host.desktop.cts`](../desktop/cts), at several densities, against osal's provider with displays in memory.

## Limitations

- Frames are the CPU's; [`gpu`](gpu) draws them with the card, and a picture still passes through memory both sides map.
- No tray, no notifications, no gamepads; the address of a page is not opened; the person's languages are not said.
- opensal 0.8, osal at a commit: `omui.host.opensal` is a preview, and its parts are not packages of the index yet.

`mlibs.compose` below it is a preview.
