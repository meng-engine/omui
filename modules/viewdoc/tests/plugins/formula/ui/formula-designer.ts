// The formula designer's view: the formula an area opens (`of`, its object's address) as its source in a text box and
// its terms a row each in reading order (indented by depth), each with a text box holding the term's own LaTeX. A term's
// box written replaces that term in the source; the source's box written replaces the whole and the terms follow. Every
// node has an explicit id; each edit is the plugin's request, sent as the person's, which writes the domain's own
// property and is taken back by the session's undo. A derivation is laid out by an agent (formula.designer.derive).
import { call, column, each, event, given, model, row, run, text, textBox, tr, view } from "openmui";

const of = given("of", "");
const written = model("written");

export default view("Formula", column({ id: "formula", gap: 6, padding: 12, grow: 1 }, [
  text({ id: "title", text: tr("formula.designer.title", { of }), style: "label" }),
  textBox({
    id: "source",
    text: call("lookup", call("lookup", written, 0), "latex", ""),
    placeholder: tr("formula.designer.latex"),
    label: tr("formula.designer.source"),
    onSubmitted: run("formula.designer.source", { at: of, latex: event.text }),
  }),
  text({ id: "terms.title", text: tr("formula.designer.terms"), style: "label" }),
  each("terms", (term) => row({ gap: 8 }, [
    text({ id: "shown", text: term.shown, style: "caption" }),
    textBox({
      id: "latex",
      text: term.latex,
      label: tr("formula.designer.term", term),
      onSubmitted: run("formula.designer.term", { term: term.term, latex: event.text }),
    }),
  ])),
]));
