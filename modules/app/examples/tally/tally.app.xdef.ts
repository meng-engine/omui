// tally: counts, wherever it stands: a window of its own on any system, a window upon a desktop, a card in a studio.
import { defineApp } from "omui/define";

const view = "ui/tally.view.xdef.ts";

export default defineApp({
  name: "tally",
  summary: "Counts up to a goal",
  version: "0.1.0",
  entry: "main.ts",
  catalogs: ["tally.ops.xdef.ts"],
  places: { windows: [{ id: "tally", view, width: 360, height: 220 }], cards: [{ id: "tally", view }] },
  messages: {
    en: { title: "Tally", left: "{$left} to go", done: "Done", less: "One less", more: "One more", again: "Begin again" },
    "zh-Hans": { title: "计数", left: "还差 {$left}", done: "完成", less: "减一", more: "加一", again: "重新开始" },
  },
  effects: ["read", "reversible"],
});
