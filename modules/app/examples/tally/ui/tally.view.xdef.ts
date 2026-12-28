// tally's view: the count, how far the goal is, and three buttons.
import { defineView } from "openmui/define";

const say = (key: string) => ({ tr: `tally.${key}` });
const asks = (verb: string, args = {}) => ({ activated: [{ verb, args }] });

export default defineView({
  omui: "0.1",
  view: {
    name: "tally",
    signals: { own: { type: "map", provided: true } },
    root: {
      type: "column",
      id: "tally",
      props: { padding: 20, gap: 12, width: "100%", height: "100%" },
      children: [
        { type: "text", id: "tally.count", props: { text: { expr: "format('{}', own.count)" }, style: "display" } },
        { type: "progress", id: "tally.progress", props: { value: { expr: "min(1.0, double(own.count) / double(own.goal))" }, width: "100%" } },
        { type: "text", id: "tally.left", props: { text: { expr: "own.count >= own.goal ? tr('tally.done') : tr('tally.left', {'left': own.goal - own.count})" }, color: "text_muted" } },
        {
          type: "row",
          id: "tally.does",
          props: { gap: 8 },
          children: [
            { type: "button", id: "tally.less", props: { text: "−1", label: say("less"), disabled: { expr: "own.count == 0" } }, on: asks("tally.add", { by: "-1" }) },
            { type: "button", id: "tally.more", props: { text: "+1", label: say("more"), variant: "primary" }, on: asks("tally.add", { by: "1" }) },
            { type: "button", id: "tally.again", props: { text: say("again"), variant: "ghost" }, on: asks("tally.reset") },
          ],
        },
      ],
    },
  },
});
