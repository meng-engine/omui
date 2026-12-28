# omui.app.view

Applications' views in an interface: their words in the person's language, and what stands at a program's places.

```cpp
import omui.app.view;

omui::app::Places places(runtime, apps, {.which = {"windows"}});
omui::dynamic([&] { return places.at("windows", "notes"); })   // another when what stands there is
```

- **A view shows what it is given** — `own`, what its application's `state` says, and the signals and lists the program names — and asks for operations; it does nothing else.
- **Checked before it stands**: `shows` says whether every view of an application reads and names only what is given.
- **Read again** when its application is another, its state kept.

`apps` is one application (`omui::app::Alone`) or the many of an interface ([workbench](https://github.com/meng-engine/workbench)'s host).

## Agent surface

What a person sees of an application an agent reads from its state, and what a person's hand on a view does is a request of the application's operation, by the person.

## A package of its own

It takes the toolkit, which `omui.app` does without.
