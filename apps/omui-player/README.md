# omui.entry.player

The main of a TypeScript application: it reads the application's manifest, registers the official components and the script languages, and runs. Saved files reload in place.

```toml
main = { from = "omui.entry.player/player" }    # in the application's mcpp.toml: no C++ of its own
```

| Target | What it is |
|---|---|
| `player` | The main for any TypeScript application |
| `closure` | The same with only the components the application's scripts import, named by `omui.build`'s `closure()` |
| `omui-player` | The player as a program, which the installed `omui` carries. It shows a directory whose application says itself what it is (`<name>.app.xdef.ts`, [docs/applications.md](../../docs/applications.md)) with nothing built; with the feature `opensal` its windows are upon a desktop of opensal's too |

The application it runs is the subject, at its own agent endpoint. A page's player is the same main built for the Web. How an application is run: [docs/cli.md](../../docs/cli.md).
