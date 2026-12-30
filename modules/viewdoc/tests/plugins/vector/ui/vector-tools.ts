// The vector tools' view: the shape an area opens (`of`, a hanim object whose shape is a path) drawn by omui's `path`
// in the box its anchors lie in; its anchors a row each, every one made a corner or smooth, split after or taken out
// by a button; the whole grown or shrunk. Every node has an explicit id; each edit is the plugin's request, sent as the
// person's, which writes the shape's own property and is taken back by the session's undo.
import { button, column, each, fmt, given, path, row, run, select, text, tr, view } from "openmui";

const of = given("of", "");
const act = (id: string, said: unknown, onActivated: object) => button({ id, text: said, variant: "ghost", onActivated });

export default view("Vector", column({ id: "vector", gap: 6, padding: 12, grow: 1 }, [
  each("path", (shown) => column({ gap: 6 }, [
    row({ id: "header", gap: 8 }, [
      text({ id: "title", text: tr("vector.tools.title", { of, count: shown.count, segments: shown.segments }), style: "label" }),
      act("grow", tr("vector.tools.grow"), run("vector.tools.offset", { of, distance: 4, join: "round" })),
      act("shrink", tr("vector.tools.shrink"), run("vector.tools.offset", { of, distance: -4, join: "round" })),
    ]),
    path({ id: "outline", d: shown.d, viewBox: shown.view_box, fill: "accent", stroke: "text", strokeWidth: 1, label: tr("vector.tools.outline", { of }), height: 180 }),
  ])),
  text({ id: "anchors.title", text: tr("vector.tools.anchors"), style: "label" }),
  each("anchors", (anchor) => row({ gap: 8 }, [
    text({ id: "place", text: tr("vector.tools.anchor", { index: anchor.index, place: anchor.place, kind: tr(fmt("vector.tools.kind.{}", anchor.kind)) }), style: "caption" }),
    act("kind", tr(select(anchor.corner, "vector.tools.to_smooth", "vector.tools.to_corner")), run("vector.tools.edit", { of, what: "kind", anchor: anchor.index, kind: select(anchor.corner, "smooth", "corner") })),
    act("split", tr("vector.tools.split"), run("vector.tools.edit", { of, what: "insert", segment: anchor.index, t: 0.5 })),
    act("remove", tr("vector.tools.remove"), run("vector.tools.edit", { of, what: "remove", anchor: anchor.index })),
  ])),
]));
