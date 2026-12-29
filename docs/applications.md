# Applications by their own description

An application says what it is once, in `<name>.app.xdef.ts` (`app@1`, `defineApp` from `omui/define`), and every program that has it reads that: omui's player in a window, Meng Studio, a desktop, a tool that installs it. Its views are view documents ([documents.md](documents.md)), its code TypeScript behind its operations.

## The description

| Field | |
|---|---|
| `name`, `version` | words of lowercase letters and digits, a `.` between; `major.minor.patch` |
| `summary`, `author` | what it is, in a line; who wrote it, as openas writes an actor |
| `needs` | `openmui`: the specification it is written against; `apps`: other applications beside it, each with a version range (`^0.1`, `1.2.3`, `*`) |
| `effects` | the most it does: `read`, `reversible`, `irreversible`, `external` |
| `budget` | what a call may take: `time`, `memory`; a program's `processor` |
| `entry`, `arguments` | its code: a module, or a program and what it is started with |
| `catalogs`, `design` | its operations; the protocol by which what it holds is edited as a design |
| `places` | where it has views: `windows` and `cards`, which any program may have; `studio` and `desk`, a studio's and a desktop's own |
| `messages` | its words in each language, English always; a view names one as `tr('<name>.<key>')` |
| `settings`, `acts`, `starts` | what a person may set; how its operations are shown as they are done; what starts it among others |

What follows from the rest is not said. An `entry` that is not a script is a program of its own; an application with `design` is a domain, one with a view has a face, one with neither is a tool. A description is read whole; each problem is said at its JSON pointer, line and column, a mistyped field with the nearest one.

`mcpp.toml` names the description in one line where a project has both, and repeats nothing of it:

```toml
[package.metadata.openmui]
app = "notes.app.xdef.ts"
```

## Its code

The code runs in a context with the language alone: no files, network, processes, clock or randomness. Its imports are `omui/app` and its own files; each call is bounded in time, memory and stack.

```ts
import { operation, state } from "omui/app";

let notes = {};
state(() => notes, (kept) => { notes = kept; });
operation("notes.set", (asked) => { const was = notes[asked.key]; notes[asked.key] = asked.text; return { undo: { op: "notes.set", key: asked.key, text: was } }; });
```

An operation its catalog declares and its code does not define, or the reverse, or one whose effect is beyond its `effects`, and it does not start. `state` is what its views show as `own`, what is kept in the person's own directory, and what stays when its files are read again. A window's view may instead be a script of its own, with openmui's whole interface (`ui/main.ts`); in a card or another product's place a view is a document. A window is light or dark as the person has their system.

## Run, packed, installed

```sh
omui dev notes                       # in a window, its files read again as they change
omui app pack --dir notes            # notes-0.1.0.bundle: every file, signed by its publisher's key
omui app install notes-0.1.0.bundle  # checked, started once, placed; the version before is kept
omui run notes                       # by its name
omui app back notes                  # the version before again
```

A name belongs to the publisher it was first installed from; another's is taken only by naming their key. Where nothing is installed — on a carried image — the program runs the application in the directory `app` beside it.

## In a program of one's own

[omui.app](../modules/app) reads, runs, packs and installs without a toolkit; [omui.app.view](../modules/app/view) puts views at a program's places. An interface made of many applications, which come and go, are edited as it runs and bounded by who wrote them, is [workbench](https://github.com/meng-engine/workbench)'s.
