# omui.host.opensal.gpu

The GPU path of a window that is a surface of [opensal](https://github.com/openlifa/opensal): [`mrender.rhi.vulkan`](https://github.com/meng-engine/mrender/blob/main/modules/rhi/vulkan) over [mvulkan](https://github.com/luban-os/mvulkan), a Vulkan driver of no platform whose card is behind a provider. No library of a window system or of a driver is linked, so an ok image draws with the machine's card as a native program does.

```cpp
omui::host::opensal::install();
omui::host::opensal::gpu::install();   // before a host is made
```

The provider is `openhal-gpu`, beside the program or on `PATH`, or the one `OPENHAL_GPU` names. Without one, and where its card is the CPU, the CPU renderer draws.

## Experimental (release 0.1)

- **Target**: the frame and first-frame times of [`omui.host.sdl3.gpu`](../../sdl3/gpu) on the same machine.
- **Gap**: neither time is measured yet.
- **Limits**: a picture reaches whoever shows it through memory both map, written by the card; a picture that stays with the card is openhal's to describe yet. A desktop that is started anew gets the CPU's pictures.
- **Graduation to preview**: the frame and first-frame measurements are at that goal on Linux, and one image draws by it on three systems.
