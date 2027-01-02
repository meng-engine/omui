# One file for every system: ok images

Preview. An application built for `x86_64-openkal` is one image that `okrun` runs on Linux, macOS and Windows. Its code and its manifest's dependencies stay as they are:

```sh
mcpp build --target x86_64-openkal --profile release   # bin/<program>.oke
okrun <program>.oke --headless --png out.png           # and every other option of omui::run
```

The workspace that builds it names the platform and the compiler:

```toml
[workspace.target.'cfg(os = "openkal")']
platform = "openkal-platform@0.34.5"
[workspace.target.x86_64-openkal]
toolchain = "llvm@23.1.3"
```

## What an image has

No system's library is in it. What a native program asks a system for, an image asks of whoever shows it:

| Capability of the SDK | Natively | In an image |
|---|---|---|
| `windows` | SDL3 ([omui.host.sdl3](../modules/host/sdl3)) | surfaces of opensal ([omui.host.opensal](../modules/host/opensal)): the desktop `OPENSAL` names, or `osal` beside the program |
| `gpu` | SDL_GPU | Vulkan by a driver in the program, its card behind a provider ([omui.host.opensal.gpu](../modules/host/opensal/gpu)): the one `OPENHAL_GPU` names, or `openhal-gpu` beside the program; the CPU draws without one |
| `terminal`, `agent`, headless runs, `--serve` | the same | the same |
| `services`, `accessibility-bridge` | the system's | not in an image yet |

A manifest says it in one row: `"omui.host.opensal" = { feature = "opensal", targets = "desktop", image = "windows" }` — `image` is the feature that asks for the provider in an image.

## Checked and measured

`omui-devtools check image --window` builds example 03 both ways and holds the image's pictures to the native program's, byte for byte: the first without a window, and the one a window of this system shows. Given `--file` and `--expects` it holds a file built elsewhere to the picture it drew there.

One image of 2027-01-02 drew the same bytes on Linux x64, on macOS (arm64, built for it beside the other) and on Android 14's emulator; the window on the Mac showed what one on Linux shows at twice the density.

Example 03 in release, 2026-12-28, Linux x64, one window upon a desktop that speaks opensal:

| | |
|---|---|
| The image | 20.5 MB; 7.1 MB compressed |
| Resident with its window open | 38 MB |
| Wake-ups in ten seconds at rest | 0 |
| A first picture without a window, the start included | 0.07 s |

`okrun` 0.10.4 or later runs it with a card; an earlier one ends the card's provider with the thread that started it.
