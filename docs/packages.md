# omui's packages

One row a package, with its label (`maturity`, D-189). Each package's README is beside its sources. The repository is three parts: the framework, the component library (`modules/components/`, `omui.ui.*`) and the component works (`gallery/`); components and works use only the framework's public interface, and the framework depends on neither.

## The framework

| Package | Label | What it is |
|---|---|---|
| [omui.core](../src) | stable | The runtime, the root package: signals, verbs, input events, tasks and who may do what ([omui.core](../src/core)) always; by default the retained view runtime ([omui.view](../src/view): elements, theme tokens, frames, actions, windows) and the semantic tree ([omui.semantic](../src/semantic): snapshots, queries, waits, checks, recording and replay) |
| [omui.viewdoc](../modules/viewdoc) | stable | View documents: checking, loading, reloading, component documents, the schema |
| [omui.expr](../modules/expr) | stable | Expressions: a CEL-compatible parser, printer and evaluator for bindings |
| [omui.theme](../modules/theme) | stable | Themes as data (`*.theme.xdef.ts`); the default, compact and style packs inside it |
| [omui.agent](../modules/agent) | stable | The agent endpoint: the tree over local IPC, JSON lines, envelopes; catalogs and their tasks |
| [omui.accessibility](../modules/accessibility) | stable | The tree served to the platform's assistive technology (UIA, NSAccessibility, AT-SPI through AccessKit) |
| [omui.accessibility.bridge](../modules/accessibility/bridge) | stable | The platform's assistive-technology service, installed by feature |
| [omui.native](../modules/native) | stable | The native-module registry: contract-typed C++ functions scripts call |
| [omui.abi](../modules/abi) | stable | The C ABI (`openmui.h`) |
| [omui.lang](../modules/lang) | stable | The script binding profile over the C ABI: script thread, views as documents, mirrored signals, handlers |
| [omui.lang.js](../modules/lang/js) | stable | JavaScript and TypeScript (QuickJS-ng): builders, signals, expressions, verbs, models |
| [omui.lang.ts](../modules/lang/ts) | stable | TypeScript's data formats, declarations and edits of builder calls (over `mlibs.ts`) |
| [omui.app](../modules/app) | preview | Applications by their own description (`app@1`): read, run, packed, installed; no toolkit |
| [omui.app.view](../modules/app/view) | preview | Applications' views at a program's places, their words |
| [omui.player](../modules/player) | stable | The player: an application's views, components and scripts, run and reloaded in place; the designer slot |
| [omui.player.cts](../modules/player/cts) | stable | The designer slot's conformance suite and its stand-in (D-314) |
| [omui.sdk](../modules/sdk) | stable | The umbrella users name (`import omui;`): the runtime, base components, default theme, `omui::run`, runtime generation |
| [omui.host.headless](../modules/host/headless) | stable | A stepped virtual clock, injected input, CPU pixels and PNG, the agent endpoint |
| [omui.host.desktop](../modules/host/desktop) | stable | The desktop host: the frame loop, windows, devices, accessibility and agent endpoint, over any window system |
| [omui.host.sdl3](../modules/host/sdl3) | stable | SDL3 as its window system: windows, input, IME, gamepads, clipboard, cursors, the CPU's frames shown |
| [omui.host.opensal](../modules/host/opensal) | preview | opensal as its window system: windows, input, text and the clipboard over a connection, no system's library linked |
| [omui.host.desktop.cts](../modules/host/desktop/cts) | preview | The window system's slot as conformance cases: windows, frames, input, the clipboard, waking |
| [omui.host.sdl3.gpu](../modules/host/sdl3/gpu) | stable | The desktop host's GPU path: SDL_GPU's device and mrender's renderer at the host's slot |
| [omui.host.web](../modules/host/web) | stable | The browser: a canvas, input, the page's document layer (find, select, links), the agent's tools |
| [omui.host.terminal](../modules/host/terminal) | preview | A terminal: character cells from the display list, keys, mouse and paste, the agent endpoint |
| [omui.host.android](../modules/host/android) | preview | Android: a self-drawn host in the platform's NativeActivity |
| [omui.entry.player](../apps/omui-player) | stable | The player's program for script-first applications |
| [omui.entry.launcher](../apps/omui-launch) | preview | Starts an application with the newest installed runtime that satisfies what it declares |
| [omui.cts](../modules/cts) | stable | The specification's level S: language-neutral scenarios and their pinned traces |
| [omui.reflect](../modules/reflect) | experimental | C++26 reflection: forms from structs (GCC 16) |
| [omui.cli](../apps/omui) | stable | The command `omui`: new, dev, run, build, test, agent, check, mcp |
| [omui.gen](../apps/omui-gen) | stable | The generator `omui-gen`: contracts to the C ABI, C++ partitions, script stubs, schemas, docs |
| [omui.mcp](../apps/omui-mcp) | stable | An MCP server for any running application |
| [omui.build](../tools/build) | stable | The build plugins: contracts to C++ and script stubs, data files carried in the program, the dist-toy pack |
| [omui.devtools](../tools/devtools) | stable | `omui-devtools`: acceptance steps, evaluations, AT-SPI, README media, benchmarks, and the repositories' common commands |

## The component library

| Package | Label | What it is |
|---|---|---|
| [omui.ui.base](../modules/components/base) | stable | The core components: button, toggle, checkbox, slider, text box …, contract-first |
| [omui.ui.canvas](../modules/components/canvas) | stable | An infinite canvas and its kit: a columnar scene, a double-precision camera, tiers of detail |
| [omui.ui.curve](../modules/components/curve) | preview | Curves edited by hand: keys, the Bézier handles of their easings, several curves, zoom, snapping, the keyboard |
| [omui.ui.graph](../modules/components/graph) | preview | Graphs edited by hand: nodes with ports, edges, a layered layout, selection, pan and zoom, the keyboard |
| [omui.ui.manipulate](../modules/components/manipulate) | preview | Boxes moved, resized, aligned and chosen by hand: handles, snapping with guides, align and distribute, a marquee |
| [omui.ui.markdown](../modules/components/markdown) | stable | CommonMark and GFM as semantic nodes; links, tasks, code, tables, streaming |
| [omui.ui.text_grid](../modules/components/text_grid) | preview | Text in cells of one size: a terminal's screen, a log, a file in hexadecimal; only changed rows drawn, chosen and copied by cells |
| [omui.ui.timeline](../modules/components/timeline) | stable | A timeline to edit: tracks of clips, a playhead, every edit undone exactly |

## The component works, samples and examples

| Package | Label | What it is |
|---|---|---|
| [omui.gallery.markdown_wall](../apps/markdown-wall) | preview | The Markdown wall: a folder's documents on the infinite canvas |
| [omui.gallery.style_gallery](../apps/style-gallery) | preview | One interface in eight style packs, edited live and exported |
| [omui.size.terminal](../tests/size/terminal), [terminal-agent](../tests/size/terminal-agent) | preview | The least terminal application, without and with its agent endpoint, held to byte budgets |
| [acme.plugins](../tests/plugins) | stable | A third-party package whose bindings and data files the build plugins make |
| [the examples](../examples) | stable | Eleven applications, 01 to 12, each a guide's code |
