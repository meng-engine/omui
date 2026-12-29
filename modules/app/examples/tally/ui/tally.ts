// tally's view: the count, how far the goal is, and three buttons.
import { button, column, expr, fmt, given, progress, row, run, select, text, tr, view } from "openmui";

const own = given("own", {});
const count = own.count, goal = own.goal;
const say = (key: string) => tr(`tally.${key}`);

export default view("tally", column({ id: "tally", padding: 20, gap: 12, width: "100%", height: "100%" }, [
  text({ id: "tally.count", text: fmt("{}", count), style: "display" }),
  progress({ id: "tally.progress", value: expr("min(1.0, double(own.count) / double(own.goal))"), width: "100%" }),
  text({ id: "tally.left", text: select(count.ge(goal), say("done"), tr("tally.left", { left: goal.sub(count) })), color: "text_muted" }),
  row({ id: "tally.does", gap: 8 }, [
    button({ id: "tally.less", text: "−1", label: say("less"), disabled: count.eq(0), onActivated: run("tally.add", { by: -1 }) }),
    button({ id: "tally.more", text: "+1", label: say("more"), variant: "primary", onActivated: run("tally.add", { by: 1 }) }),
    button({ id: "tally.again", text: say("again"), variant: "ghost", onActivated: run("tally.reset") }),
  ]),
]));
