// omui.app — an application written in TypeScript, as data and code: what it says of itself, its code run behind its
// operations, its state kept, and how it is packed, installed and gone back to. It draws nothing: its views are placed by
// omui.app.view, in a window of its own or among others. An interface made of many applications (workbench) and a
// program that shows one (omui-player) are made with the same.
//
//   :manifest  what it says of itself, `app@1`: needs, effects, code, places
//   :declared  the kind's define module (`omui/define`) and declarations evaluated to snapshots
//   :reading   what the readers of snapshots share
//   :script    its code's context: the language alone, and `request` through whoever asked
//   :running   one that runs: a subject behind its catalog, its state kept
//   :apps      those that run, one alone or many
//   :package   packed as one signed file; installed, the version before kept
export module omui.app;

export import :manifest;
export import :declared;
export import :reading;
export import :script;
export import :running;
export import :apps;
export import :package;
