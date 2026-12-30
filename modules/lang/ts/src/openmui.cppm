// omui.lang.ts:openmui — the `openmui` module's JavaScript, once for its two ways of running (D-599):
//
//   an application's script    `N` is its runtime's table (omui.lang.js): what it builds is mounted, its handlers are
//                              functions, and a builder is appended for every component the runtime has registered
//   a view evaluated           `N` is `evaluated_table`: the module runs once and gives a view document (`view(name,
//                              tree)`), whose events do what is said of them (`run`, `set`, `emit`); no script stays
//
// `openmui_module` is the second, whole; the components a file names there are its builders (`with_builders`).
export module omui.lang.ts:openmui;

import std;
import mlibs.ts;

export namespace omui::lang::ts {

// The options that let a module make a view: "openmui", and the builders each file names. Alone, or added to others.
[[nodiscard]] mlibs::ts::DataOptions view_options(mlibs::ts::DataOptions options = {});
// The JavaScript of `openmui` as a data module imports it.
[[nodiscard]] std::string openmui_module();
// A file's JavaScript whose imports from "openmui" ask for the builders they name: every name that is not the module's
// own is a component's (`toolButton`: tool_button). Whether there is one is for the document's reader to say.
[[nodiscard]] std::string with_builders(std::string code);
// The module such an import asks for; none: `name` is not of that kind.
[[nodiscard]] std::optional<std::string> builders_module(std::string_view name);

// The same for a runtime: its table is `globalThis.__omui`, and its builders are appended.
[[nodiscard]] std::string openmui_of_a_runtime();

}  // namespace omui::lang::ts

namespace omui::lang::ts {

// Before the module, what it stands on: `N` a runtime does, `V` a view's evaluation does.
constexpr std::string_view of_a_runtime = R"js(
const N = globalThis.__omui;
const V = {
  given() { throw new Error("given(…) is a view's: what the program that shows it has; a script's own state is signal(initial)"); },
  namesIn() { throw new Error("expr(…) is a view's: a script's expression is made of its signals, count.add(1), call(\"max\", a, b)"); },
  declared() { throw new Error("view(…) is evaluated, by the program that shows it; a script shows an element: mount(\"main\", element)"); },
  model: () => [],
  row: (body, depth) => depth ? "row" + (depth + 1) : "row",
};
)js";
constexpr std::string_view of_a_view = R"js(
const signals = new Map(), models = new Set();
const N = new Proxy({
  catalog: () => '{"components":{}}',
  keepsBuiltAt: () => globalThis.__keepsBuiltAt === true,
  signalCreate(initial, name, type) {
    if (name === "") throw new Error(`a view's signal has a name: signal(${initial}, "count")`);
    const value = JSON.parse(initial);
    return declare(name, { type: type || typeOf(value), value });
  },
}, { get: (table, name) => table[name] ?? (() => { throw new Error("a view is evaluated once, before there is a window: it mounts, asks and changes nothing (`" + String(name) + "`)"); }) });
const typeOf = (v) => v === null || v === undefined ? "any" : typeof v === "boolean" ? "bool" : typeof v === "string" ? "string" : typeof v === "number" ? (Number.isInteger(v) ? "int" : "double") : Array.isArray(v) ? "list" : "map";
function declare(name, as) {
  const known = signals.get(name);
  if (known !== undefined && JSON.stringify(known) !== JSON.stringify(as)) throw new Error(`the signal \`${name}\` is declared twice, and not alike`);
  signals.set(name, as);
  return name;
}
const V = {
  given: (name, example, type) => declare(name, { type: type || typeOf(example), provided: true }),
  // The names of what is declared that a text of an expression has, outside of its strings and not as a field.
  namesIn(text) {
    const words = new Set(text.replace(/'(?:[^'\\]|\\.)*'|"(?:[^"\\]|\\.)*"/g, " ").match(/(?<![\w.])[A-Za-z_]\w*/g) ?? []);
    return [...[...signals.keys()].filter((name) => words.has(name)), ...[...models].filter((name) => words.has(name)).map((name) => "=" + name)];
  },
  declared: () => Object.fromEntries(signals),
  model(name) { models.add(name); return ["=" + name]; },
  // A row is called what its function calls it: `(place) => …`, in an expression's text too.
  row: (body, depth) => /^\(?\s*([A-Za-z_]\w*)\s*\)?\s*=>/.exec(String(body))?.[1] ?? (depth ? "row" + (depth + 1) : "row"),
};
)js";

constexpr std::string_view prelude = R"js(

export class OmuiError extends Error {
  constructor(message) { super(message); this.name = "OmuiError"; }
}
function native(f, ...args) {
  try { return f(...args); } catch (e) { throw new OmuiError(String(e && e.message !== undefined ? e.message : e)); }
}

const json = (v) => JSON.stringify(v === undefined ? null : v);
const merge = (a, b) => [...new Set([...a, ...b])];

// What an expression says, under keys no field of a row can have.
const TEXT = Symbol("text"), SIGNALS = Symbol("signals"), LOOSE = Symbol("loose");
export class Expr {
  constructor(text, signals) { this[TEXT] = text; this[SIGNALS] = signals; }
  get text() { return this[TEXT]; }
  get signals() { return this[SIGNALS]; }
  field(name) { return new Expr(part(this) + "." + name, this[SIGNALS]); }
  // An element of a list, or a value of a map: list.at(0), map.at("key").
  at(index) { const i = operand(index); return new Expr("(" + this[TEXT] + ")[" + i[TEXT] + "]", merge(this[SIGNALS], i[SIGNALS])); }
  toString() { return "Expr(" + this[TEXT] + ")"; }
}
// In a larger one: what was written as a text is one thing there.
const part = (e) => e[LOOSE] ? "(" + e[TEXT] + ")" : e[TEXT];
// A value as an expression's: a list and a map with what is in them, a message.
function operand(v) {
  if (v instanceof Expr) return v;
  if (v instanceof Signal) return v.expr;
  if (v instanceof Tr) return call("tr", v.key, ...(v.args.length > 0 ? [Object.fromEntries(v.args)] : []));
  if (v === null || typeof v !== "object") return new Expr(json(v), []);
  const all = (Array.isArray(v) ? v : Object.values(v)).map(operand), names = Object.keys(v);
  const text = Array.isArray(v) ? "[" + all.map((a) => a[TEXT]).join(", ") + "]" : "{" + all.map((a, i) => json(names[i]) + ": " + a[TEXT]).join(", ") + "}";
  return new Expr(text, all.reduce((s, a) => merge(s, a[SIGNALS]), []));
}
function bin(op, a, b) {
  a = operand(a); b = operand(b);
  return new Expr("(" + part(a) + " " + op + " " + part(b) + ")", merge(a[SIGNALS], b[SIGNALS]));
}
function un(op, a) { a = operand(a); return new Expr(op + "(" + a[TEXT] + ")", a[SIGNALS]); }

export const add = (a, b) => bin("+", a, b), sub = (a, b) => bin("-", a, b), mul = (a, b) => bin("*", a, b);
export const div = (a, b) => bin("/", a, b), mod = (a, b) => bin("%", a, b), neg = (a) => un("-", a);
export const eq = (a, b) => bin("==", a, b), ne = (a, b) => bin("!=", a, b), lt = (a, b) => bin("<", a, b);
export const le = (a, b) => bin("<=", a, b), gt = (a, b) => bin(">", a, b), ge = (a, b) => bin(">=", a, b);
export const and = (a, b) => bin("&&", a, b), or = (a, b) => bin("||", a, b), not = (a) => un("!", a);
export function call(name, ...args) {
  const ops = args.map(operand);
  return new Expr(name + "(" + ops.map((a) => a[TEXT]).join(", ") + ")", ops.reduce((s, a) => merge(s, a[SIGNALS]), []));
}
// An expression by its text, where the functions here do not reach: expr("size(rows) > 0 ? rows[0].name : ''").
export function expr(text) {
  const made = new Expr(String(text), V.namesIn(String(text)));
  made[LOOSE] = true;
  return made;
}
export const fmt = (pattern, ...args) => call("format", pattern, ...args);
export function select(c, a, b) {
  // select(props, children) is the select component's builder; select(cond, a, b) an expression.
  if (arguments.length < 3) return element("select", c, a);
  c = operand(c); a = operand(a); b = operand(b);
  return new Expr("(" + part(c) + " ? " + part(a) + " : " + part(b) + ")", merge(merge(c[SIGNALS], a[SIGNALS]), b[SIGNALS]));
}
for (const [m, f] of Object.entries({ add, sub, mul, div, mod, eq, ne, lt, le, gt, ge, and, or }))
  Expr.prototype[m] = function (b) { return f(this, b); };
Expr.prototype.not = function () { return not(this); };
Expr.prototype.neg = function () { return neg(this); };

export class Signal {
  // (By its name where the module is evaluated, by its number in a runtime.)
  constructor(handle) { this.handle = handle; this.expr = new Expr(typeof handle === "string" ? handle : "s" + handle, [handle]); }
  get() { return JSON.parse(N.signalGet(this.handle)); }
  get value() { return this.get(); }
  set value(v) { this.set(v); }
  set(v) { N.signalSet(this.handle, json(v)); }
  update(f) { this.set(f(this.get())); }
  watch(f) { N.signalWatch(this.handle, (t) => f(JSON.parse(t))); }
  toString() { return "Signal(s" + this.handle + ")"; }
}
for (const m of ["add", "sub", "mul", "div", "mod", "eq", "ne", "lt", "le", "gt", "ge", "and", "or", "not", "neg", "field", "at"])
  Signal.prototype[m] = function (...a) { return this.expr[m](...a); };
// `key`: its name, by which a reload keeps its value and a view declares it; `type`: a view's, where the initial value
// does not say it (a double that begins as 0).
export function signal(initial, key, type) { return new Signal(native(N.signalCreate, json(initial), key === undefined ? "" : String(key), type === undefined ? "" : String(type))); }
// A signal whoever shows a view gives it, by its name; `example` says what is in it. A map's fields are its own: state.view.
export function given(name, example, type) {
  const made = new Signal(native(V.given, String(name), example, type));
  return new Proxy(made, { get(t, k) {
    if (k === "at" || k === "field") return (which) => rowProxy(t.expr[k](which));
    return typeof k !== "string" || k in t ? t[k] : rowProxy(t.expr.field(k));
  } });
}

// What an event does, said and not run: the runtime does it where there is no script. `run` a verb by its arguments' names,
// `set` a signal, `emit` an event of the view's; a list of them is done in order.
class Does { constructor(what) { Object.assign(this, what); } }
export const run = (verb, args = {}) => new Does({ verb: String(verb), args });
export function set(signal, value) {
  if (!(signal instanceof Signal)) throw new OmuiError("set(signal, value)");
  return new Does({ set: signal, value });
}
export const emit = (event, args = {}) => new Does({ emit: String(event), args });
const does = (v) => v instanceof Does || (Array.isArray(v) && v.length > 0 && v.every((one) => one instanceof Does));

class Tr { constructor(key, args) { this.key = key; this.args = args; } }
// tr("inbox.count", { count }): a message, its arguments by name (MessageFormat 2). Where the key is worked out, or a row is
// all its arguments — tr(select(seat.taken, "seat.taken", "seat.free"), seat) — it is an expression.
export const tr = (key, args = {}) => key instanceof Expr || args instanceof Expr ? call("tr", key, ...(args instanceof Expr || Object.keys(args).length > 0 ? [args] : [])) : new Tr(key, Object.keys(args).sort().map((n) => [n, operand(args[n])]));

const catalog = JSON.parse(N.catalog());
const snakes = new Map();
function snake(s) {
  let known = snakes.get(s);
  if (known === undefined) snakes.set(s, known = s.replace(/[A-Z]/g, (c) => "_" + c.toLowerCase()));
  return known;
}
const bindable = (type, prop) => {
  const c = catalog.components[type];
  return !!(c && c.props[prop] && c.props[prop].bindable);
};

export class Element {
  constructor(fields) { Object.assign(this, fields); }
}
// Where the script built an element, in development mode (Live Design maps a
// node to its source and back): the stack's first frame outside openmui's own
// modules, its file without a reload's version.
function builtAt() {
  for (const line of String(new Error().stack).split("\n")) {
    const at = /([^\s()]+):(\d+):(\d+)\)?\s*$/.exec(line);
    if (!at || at[1] === "openmui" || at[1].startsWith("openmui:")) continue;
    return at[1].replace(/#.*$/, "") + ":" + at[2] + ":" + at[3];
  }
  return undefined;
}
export function element(type, props, children) {
  if (Array.isArray(props) || props instanceof Element) { children = props; props = {}; }
  // What is no object of properties has none of them: `text(row.title)` would be an empty text, and nobody told.
  if (props && (typeof props !== "object" || [Expr, Signal, Tr, Model, Does].some((of) => props instanceof of)))
    throw new OmuiError(type + ": its properties are an object, " + type + "({ … }), or what is inside of it an element or a list");
  const el = { type, id: "", props: {}, on: {}, animate: null, children: [], region: null };
  if (N.keepsBuiltAt()) el.builtAt = builtAt();
  for (const [k, v] of Object.entries(props || {})) {
    if (v === undefined) continue;
    if (k === "id") el.id = String(v);
    else if (k === "animate") el.animate = v;
    else if (k.length > 2 && k.startsWith("on") && (typeof v === "function" || does(v))) el.on[snake(k.slice(2)).replace(/^_/, "")] = v;
    else el.props[snake(k)] = v;
  }
  el.children = [children === undefined ? [] : children].flat(Infinity).filter((c) => c !== null && c !== undefined && c !== false);
  for (const c of el.children)
    if (!(c instanceof Element)) throw new OmuiError(type + ": a child is not an element (text({...}), when(...) …)");
  return new Element(el);
}

let depth = 0;
function rowProxy(e) {
  // (`text` and `signals` are fields as any other; one that is called as a method of an expression is, is `row.field("at")`.)
  return new Proxy(e, { get(t, k) {
    if (k === "at" || k === "field") return (which) => rowProxy(t[k](which));
    return typeof k !== "string" || (k in t && k !== "text" && k !== "signals") ? t[k] : rowProxy(t.field(k));
  } });
}
// In an event's arguments, what the event brings: run("note.rename", { to: event.value }).
export const event = rowProxy(new Expr("event", []));
export const when = (cond, then, otherwise) =>
  new Element({ region: { kind: "when", cond: operand(cond), then: [then ?? []].flat(Infinity), else: [otherwise ?? []].flat(Infinity) } });
export function each(model, body, where) {
  const variable = V.row(body, depth);
  depth++;
  let el;
  try {
    const row = rowProxy(new Expr(variable, []));
    el = body(row);
    // A filter of the row's own fields: (row) => row.done.not().
    if (typeof where === "function") where = where(row);
  } finally { depth--; }
  if (!(el instanceof Element)) throw new OmuiError("each: the function answers one element, the view of a row");
  return new Element({ region: { kind: "each", model, variable, where: where === undefined ? null : operand(where), body: el } });
}
export const slot = (name) => new Element({ region: { kind: "slot", name } });

// Whether a value is another at another time: an expression, or a list or a map with one in it.
const moves = (v) => v instanceof Expr || v instanceof Signal || v instanceof Tr || (v !== null && typeof v === "object" && Object.values(v).some(moves));
function prop(type, name, v) {
  if (v instanceof Signal) return bindable(type, name) ? { b: v.handle } : { e: v.expr[TEXT], s: v.expr[SIGNALS] };
  if (v instanceof Model && name === "model") return { c: v.name };
  if (v instanceof Expr) return { e: v[TEXT], s: v[SIGNALS] };
  if (v instanceof Tr) return { t: v.key, a: Object.fromEntries(v.args.map(([n, x]) => [n, { e: x[TEXT], s: x[SIGNALS] }])) };
  if (moves(v)) return prop(type, name, operand(v));
  return { c: v };
}
// A model by its name: a script's rows are a model's.
function listed(model) {
  if (typeof model === "string") return model;
  if (model instanceof Model) return model.name;
  if (model instanceof Expr) throw new OmuiError("each: `" + model[TEXT] + "` is a list of an expression's, which a view shows; a script's rows are a model's");
  throw new OmuiError("each(model, (row) => …): a model's name, or model(name)");
}
// What was said of an event, done by a script: what it is given is known here, or it is a function's to find out.
function done(what) {
  const now = (v) => {
    if (v instanceof Signal) return v.get();
    if (v instanceof Expr || v instanceof Tr) throw new OmuiError("an expression in run(…) or set(…) is a view's; in a script the handler is a function: (event) => …");
    return v;
  };
  if (what.emit !== undefined) throw new OmuiError("emit(…) is a view's: a script calls what it has to tell");
  if (what.set !== undefined) return what.set.set(now(what.value));
  invoke(what.verb, Object.fromEntries(Object.entries(what.args).map(([name, v]) => [name, now(v)])));
}
// Each element as `make(one, all)` says it, the first first, those within it after it: without a call a level, since a view is
// nested deep and a script's stack is small. `all` takes the ones within and gives the list they are said in.
function nested(root, make) {
  const left = [];
  const all = (ones) => {
    const list = new Array(ones.length);
    for (let i = ones.length - 1; i >= 0; --i) left.push([ones[i], list, i]);
    return list;
  };
  const whole = all([root]);
  while (left.length > 0) {
    const [one, list, at] = left.pop();
    list[at] = make(one, all);
  }
  return whole[0];
}
function serialize(root, handlers) {
  const single = [];  // a row's body is one, and is said as one
  const made = nested(root, (el, all) => {
    if (el.region) {
      const r = el.region;
      if (r.kind === "when") {
        const last = all(r.else);
        return { region: { kind: "when", cond: { e: r.cond[TEXT], s: r.cond[SIGNALS] }, then: all(r.then), else: last } };
      }
      if (r.kind === "each") {
        const region = { kind: "each", model: listed(r.model), variable: r.variable,
                         where: r.where && { e: r.where[TEXT], s: r.where[SIGNALS] }, body: all([r.body]) };
        single.push(region);
        return { region };
      }
      return { region: { kind: "slot", name: r.name } };
    }
    const props = {};
    for (const [k, v] of Object.entries(el.props)) props[k] = prop(el.type, k, v);
    const on = {};
    for (const [e, f] of Object.entries(el.on)) { on[e] = handlers.length; handlers.push(typeof f === "function" ? f : () => [f].flat().forEach(done)); }
    return { type: el.type, id: el.id, props, on, animate: el.animate, children: all(el.children), built_at: el.builtAt };
  });
  for (const region of single) region.body = region.body[0];
  return made;
}

export function mount(slotName, el) {
  if (!(el instanceof Element)) throw new OmuiError("mount(slot, element)");
  const handlers = [];
  native(N.mount, String(slotName), JSON.stringify(serialize(el, handlers)), handlers);
}
// A view as data (D-598): `export default view("find", row({ … }, [ … ]))` is its document, which a program other than the
// script's own shows — a plugin's place, a card. The signals its module declares and the models it shows are its.
export function view(name, el) {
  if (!(el instanceof Element)) throw new OmuiError("view(name, element)");
  const models = {};
  const uses = (one) => { if (one.startsWith("=")) models[one.slice(1)] = "row"; };
  const text = (e) => { e = operand(e); e[SIGNALS].forEach(uses); return e[TEXT]; };
  const said = (map) => Object.fromEntries(Object.entries(map).map(([n, v]) => [n, v !== null && typeof v !== "string" && !(v instanceof Object) ? v : text(v)]));
  const valued = (v, name) => {
    if (v instanceof Signal) return { signal: v.handle };
    if (v instanceof Model && name === "model") return listing(v);  // a component that shows the rows itself asks for them by name
    if (v instanceof Expr) return { expr: text(v) };
    if (v instanceof Tr) return v.args.length > 0 ? { tr: v.key, args: Object.fromEntries(v.args.map(([n, x]) => [n, text(x)])) } : { tr: v.key };
    if (moves(v)) return { expr: text(v) };
    // A map that could be read as one of these is said to be a value.
    return v !== null && typeof v === "object" && ["signal", "expr", "bind", "tr", "value"].some((key) => key in v) ? { value: v } : v;
  };
  const act = (one) => {
    if (typeof one === "function") throw new OmuiError("a view's event is said, not run: run(\"note.add\", { … }), set(signal, value), emit(\"chosen\")");
    if (one.set !== undefined) return one.value !== null && typeof one.value === "object" ? { set: one.set.handle, expr: text(one.value) } : { set: one.set.handle, value: one.value };
    const args = said(one.args), named = one.verb !== undefined ? { verb: one.verb } : { emit: one.emit };
    return Object.keys(args).length > 0 ? { ...named, args } : named;
  };
  const listing = (model) => {
    if (model instanceof Expr && !(model instanceof Model)) return text(model);
    if (model instanceof Model) model = model.name;
    models[String(model)] = "row";
    return String(model);
  };
  const root = nested(el, (one, all) => {
    if (one.region) {
      const r = one.region;
      if (r.kind === "slot") return { slot: r.name };
      if (r.kind === "when") {
        const cond = text(r.cond), last = r.else.length > 0 ? { else: all(r.else) } : {};
        return { if: cond, then: all(r.then), ...last };
      }
      return { for: r.variable, in: listing(r.model), ...(r.where ? { where: text(r.where) } : {}), body: all([r.body]) };
    }
    const out = { type: one.type };
    if (one.id !== "") out.id = one.id;
    if (Object.keys(one.props).length > 0) out.props = Object.fromEntries(Object.entries(one.props).map(([k, v]) => [k, valued(v, k)]));
    if (Object.keys(one.on).length > 0) out.on = Object.fromEntries(Object.entries(one.on).map(([e, f]) => [e, [f].flat().map(act)]));
    if (one.animate) out.animate = one.animate;
    if (one.children.length > 0) out.children = all(one.children);
    if (one.builtAt) out.built_at = one.builtAt;
    return out;
  });
  const signals = native(V.declared);
  return Object.freeze({ kind: "view", format: "view@1",
    value: { omui: "0.1", view: { name: String(name), ...(Object.keys(signals).length > 0 ? { signals } : {}), ...(Object.keys(models).length > 0 ? { models } : {}), root } } });
}
export const unmount = (slotName) => native(N.unmount, String(slotName));
export const document = (el) => JSON.parse(native(N.document, JSON.stringify(serialize(el, []))));

function answer(text) {
  const records = JSON.parse(text);
  let data = true;
  for (const r of records) {
    if (r.kind === "error") throw new OmuiError(r.code + ": " + (r.message ?? ""));
    if (r.kind === "data") data = r.data;
  }
  return data;
}
export function verb(name, options, fn) {
  if (typeof options === "function") { fn = options; options = {}; }
  native(N.verb, String(name), json(options ?? {}), (args) => json(fn(JSON.parse(args))));
}
export const invoke = (name, args) => answer(native(N.invoke, String(name), json(args ?? {})));
// A task to begin with (spec §5): its steps, each a verb or a node's action, run as written by an agent new here.
export function task(name, options) {
  const o = options ?? {};
  const steps = (o.steps ?? []).map((s) => ({ verb: s.verb, node: s.node, action: s.action, args: s.args, dry_run: s.dryRun }));
  native(N.task, json({ name: String(name), summary: o.summary, steps }));
}
// The runtime's theme: theme("dark", "compact") or theme(["dark", "compact"]) —
// a theme, then overlays; themes() lists them and the current composition.
export function theme(...layers) {
  const l = layers.length === 1 && Array.isArray(layers[0]) ? layers[0] : layers;
  native(N.theme, json(l.map(String)));
}
export const themes = () => JSON.parse(N.themes());
// A native module's function (component-binding §8), as openmui:native/<name>
// calls it: positional arguments, a result; an `async` one, a promise of it.
export function __native(module, fn, isAsync, args) {
  const a = json(args.map((v) => (v === undefined ? null : v)));
  if (isAsync) return N.nativeAsync(module, fn, a).then((t) => JSON.parse(t), (why) => { throw new OmuiError(String(why)); });
  return JSON.parse(native(N.nativeCall, module, fn, a));
}
export const act = (request) => answer(native(N.act, json(request)));
export const snapshot = (query) => answer(native(N.snapshot, json(query ?? {})));
// A model: its rows are changed by a script, shown by `each`, and counted by an expression: call("size", model("inbox")).
class Model extends Expr {
  constructor(name) { super(name, V.model(name)); this.name = name; }
  rows() { return JSON.parse(native(N.rows, this.name)); }
  splice(from, remove, rows) { native(N.splice, this.name, from, remove, json(rows ?? [])); }
  push(rows) { native(N.splice, this.name, this.rows().length, 0, json(rows)); }
  clear() { native(N.splice, this.name, 0, 0x7fffffff, "[]"); }
}
export const model = (name) => new Model(String(name));
export function find(selector) {
  const handle = native(N.find, typeof selector === "string" ? selector : json(selector));
  return {
    handle,
    get: (p) => JSON.parse(native(N.get, handle, String(p))),
    set: (props) => native(N.set, handle, json(Object.fromEntries(Object.entries(props).map(([k, v]) => [snake(k), v])))),
  };
}
export const log = (...a) => N.log(a.map(String).join(" "));
// Text on the person's clipboard (spec §6), where the host has one and allows it now; nothing is read back.
export const copy = (text) => { native(N.copy, String(text)); };
// The person's own agent, through a bridge on their machine (spec §6): looking for it starts here (the pairing code to
// give it, "" where the host cannot link one); how the link stands is a signal the runtime keeps.
export const linkAgent = () => native(N.linkAgent);
export const agentLink = () => new Signal(native(N.agentLink));
export const nil = null;
)js";

}  // namespace omui::lang::ts
