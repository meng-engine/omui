// The world panel's view: the world an area opens (`of`, a world document of meng's) with Play, Stop and Step, its
// seats a row each with Sit and Leave (Meng Studio's `studio.sit` and `studio.leave`: the person sits, through their own
// session), and the events of its consequences a row each. Every node has an explicit id; play, stop and step are the
// plugin's requests, sent as the person's.
import { button, column, each, given, row, run, select, text, tr, view } from "openmui";

const of = given("of", "");
const act = (id: string, onActivated: object, variant = "ghost") => button({ id, text: tr(`world.panel.${id}`), variant, onActivated });
const title = (id: string, said: unknown) => text({ id, text: said, style: "label" });

export default view("World", column({ id: "world", gap: 6, padding: 12, grow: 1 }, [
  title("title", tr("world.panel.title", { of })),
  row({ id: "controls", gap: 8 }, [
    act("play", run("world.panel.play", { of }), "primary"),
    act("step", run("world.panel.step", { steps: 30 })),
    act("stop", run("world.panel.stop")),
  ]),
  title("seats.title", tr("world.panel.seats")),
  each("seats", (seat) => row({ gap: 8 }, [
    text({ id: "shown", text: tr(select(seat.sitter.eq(""), "world.panel.empty", "world.panel.taken"), seat), style: "caption" }),
    act("sit", run("studio.sit", { subject: "world", at: seat.field("at") })),
    act("leave", run("studio.leave", { subject: "world", at: seat.field("at") })),
  ])),
  title("events.title", tr("world.panel.events")),
  each("events", (mark) => text({ text: tr(select(mark.kind.eq("touch"), "world.panel.touch", "world.panel.part"), mark), style: "caption" })),
]));
