# omui.app

An application written in TypeScript: what it says of itself once, its code behind its operations, packed as one signed file and installed. The same files stand in a window of their own on any system, as a card in an interface and upon a desktop. The package draws nothing and knows no toolkit; [omui.app.view](view) shows them.

```ts
// notes.app.xdef.ts
import { defineApp } from "omui/define";
export default defineApp({
  name: "notes", version: "0.1.0", summary: "Notes, found as you type",
  entry: "main.ts", catalogs: ["notes.ops.xdef.ts"], effects: ["read", "reversible"],
  places: { windows: [{ id: "notes", view: "ui/notes.view.xdef.ts" }], cards: [{ id: "today", view: "ui/today.view.xdef.ts" }] },
});
```

```cpp
import omui.app;

auto notes = omui::app::Alone::start("notes", kept_in);        // its operations: (*notes)->subjects()
auto packed = omui::app::pack("notes", key);                   // one file, signed
auto placed = omui::app::Applications(directory).install(packed->bytes);
```

| Part | |
|---|---|
| `manifest` | `app@1` read whole, each problem at its place |
| `script`, `running` | its code in a context with the language alone, bounded; its state kept in a file |
| `apps` | `Apps`, what shows applications asks; `Alone`, one by itself |
| `package` | signed files; `Applications`: installed by name, the version before kept, gone back to |

What the description holds and what follows from it: [docs/applications.md](../../docs/applications.md). `omui app` packs and installs, `omui run NAME` runs.

## Agent surface

Its operations are its catalog's, a subject like any other: a person's press and an agent's request are the same operation. Each is decided within the effects it declares; what its code asks of others is asked by whoever asked it. Its state is read by `state`, its `undo` is in its answers.

## A package of its own

It holds no toolkit: a desktop's core and a tool install and run applications and draw nothing.

Example: [tally](examples/tally).
