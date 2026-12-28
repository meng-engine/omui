// A view plugin's manifest, as the design's §9.1 writes one.
import { defineApp } from "omui/define";

export default defineApp({
  name: "animation.timeline",
  version: "0.1.0",
  catalogs: ["timeline.ops.xdef.ts"],
  entry: "main.ts",
  places: {
    cards: [{ id: "keys", view: "ui/keys.ts" }],
    studio: {
      editors: [{ id: "timeline", opens: ["timeline"], view: "ui/timeline.ts" }],
      widgets: [{ type: "ease", view: "ui/ease-widget.ts" }],
    },
  },
  settings: { snap: { type: "duration", default: 0.0166 } },
  starts: { kinds: ["timeline"], operations: ["timeline.*"] },
  needs: { apps: ["hanim.design@^0.1"] },
  effects: ["read", "reversible"],
});
