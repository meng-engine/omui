# omui.lang.ts

omui's TypeScript over the tool kernel's ([mlibs.ts](https://github.com/meng-engine/mlibs/blob/main/modules/base/ts): types blanked, modules evaluated): omui's data formats, the module `openmui` that views are written with, the declarations of components and native modules, and the edits of a view's builder calls (D-138, D-139, D-157, D-598).

TypeScript is the one upper-level language of omui: code, config and data at once. It is a package of its own (D-99) because both the runtime (omui.lang.js) and the build-time generator (omui-gen) read omui's TypeScript, and the generator must not depend on the runtime.

## Data formats (`:define`)

`evaluate(file)` is mlibs.ts's with three define modules, by layer (D-157, D-209): `"openmui/define"` has the spec's formats (`defineContract`, `defineNative`), `"omui/define"` the implementation's (`defineConfig`, `defineTheme`, `defineStyle`, `defineMotion`, `defineMatter`, `defineKeymap` — omui.ui.base's key bindings, keymap@1 …), `"mlibs/define"` the foundation's that omui's tools read too (`defineOps`, mlibs.ops's; `defineProject` and `defineProfile`, mlibs.project's). `omui_define_types()` and `foundation_define_types()` give the TypeScript declarations of `"omui/define"` and of `"mlibs/define"`'s catalogs and identities; `"openmui/define"`'s are the spec's (`spec/stubs/define.d.ts`). In an application's page `evaluate(file)` says it is the build's to do; a tool in a page calls `mlibs::ts::evaluate(file, data_options())`.

## Views written with builders (`:openmui`, `:view_source`)

`openmui` is one JavaScript module with two uses. A script that runs is given it by omui.lang.js, over the runtime's functions. A view placed in another's interface, or drawn in a designer, is evaluated once with `evaluate(file, view_options())`: `view(name, tree)` gives the view document of the same calls (view@1), in which a signal's use is a binding and a handler a list of actions. Every component of the contracts is a builder by its name.

`view_source` is the way back: `at(source, pointer)` is where the value at a pointer of the document is written in the module, `written(json)` a document's element as builder calls. omui.viewdoc.design changes a view by them, the rest of its text as it was.

## Declarations (`:declare`)

`declare_components(shapes, options)` and `declare_natives(shapes, options)` write the TypeScript declarations of components' builders and native modules, the same text for omui-gen, `design.api` and an application's `.omui/types`.

## Edits of builder calls (`:edit`)

`builder_call_at`, `set_property`, `remove_property`, `insert_child` and `remove_call` find and edit the builder call at a line and column of a view's source, the rest of the text as it was (Live Design). The text is lexed, and its object of properties and list of children spliced, by mlibs.ts:source (D-389); what is omui's is the builder call found among its tokens. A failure is an `EditError` on the error contract (`omui.ts.no-call`, `omui.ts.no-place` …).
