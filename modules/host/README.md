# modules/ui/host

Hosts run a runtime: they bring the clock, the input and the surface (D-77: a host is a plugin; nothing below depends on one).

| Package | |
|---|---|
| [android](android) | Android (W10): the NativeActivity's window drawn by the framework, touches and keys (Back is Escape), the display's density as the scale, pausing and resuming; the application is the library the platform loads (an APK by dist-apk, no Java), its default fonts unpacked from the APK's assets |
| [headless](headless) | A stepped virtual clock, injected input, CPU pixels and PNG, the agent endpoint: tests, agents and video |
| [terminal](terminal) | A terminal's character cells (preview, D-249): the same view read from the display list into cells, text measured in cells, keys, mouse (SGR), paste and focus, frames as values (text baselines), the agent endpoint with the picture as a subject |
| [desktop](desktop) | The loop of a desktop's windows, whichever system has them: it sleeps until an event, a timer or an agent's request; GPU or CPU frames, several windows, effect reloading, the agent endpoint. The window system and the system's services are installed at its slots; [desktop/cts](desktop/cts) holds each to the same cases |
| [sdl3](sdl3) | SDL3 as that window system: windows (system- or framework-drawn), input, IME, clipboard, gamepads (SDL's mapping database); [sdl3/gpu](sdl3/gpu) its GPU device |
| [opensal](opensal) | opensal as that window system (preview): the same over a connection, with no system's library, for a program upon a desktop that speaks opensal and for an ok image; CPU frames |
| [web](web) | The browser (wasm32-emscripten, one thread): a canvas, requestAnimationFrame, pointer, touch, keys and gamepads, input methods in a hidden textarea, the clipboard, the semantic tree as a hidden DOM, `window.omui` for the page's agents, the store on localStorage, CPU frames on the canvas; Toy's SDK in [web/toy](web/src/toy) |

Web is a priority target. Platform SDKs such as bilibili Toy are Web
sub-backends: reuse the common runtime/rendering path and adapt only the
platform's bridge, permissions, lifecycle and delivery constraints. A host,
graphics/compute/audio device backend and package/output target are separate
choices; adding one must not fork upper-layer application or engine logic.

The multi-engine architecture
defines the staged expansion: validate new public capabilities with a reference
platform, then implement additional backends against shared and target-specific
CTS. The terminal host is the cell-rendering target, distinct from a CLI: it
reuses the state, semantics, actions and components of a window, presented in
character cells (terminal design, D-249).
