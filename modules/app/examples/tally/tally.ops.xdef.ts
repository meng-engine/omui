// tally's operations: what a person's hand on it does, an agent asks for by the same names.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "tally",
  module: "tally",
  namespace: "tally",
  doc: "A count and its goal: `tally.add` counts, `tally.read` says where it is.",
  operations: [
    {
      name: "tally.add",
      effect: "reversible",
      summary: "Counts on, or back where `by` is negative",
      params: [{ name: "by", type: "integer", doc: "how many (1)", optional: true }],
      result: "json",
      undo: "the same with the other sign (its answer's `undo`)",
      examples: [{ op: "tally.add" }, { op: "tally.add", by: -1 }],
    },
    {
      name: "tally.reset",
      effect: "reversible",
      summary: "Begins again at none",
      params: [],
      result: "json",
      undo: "tally.add of what there was (its answer's `undo`)",
      examples: [{ op: "tally.reset" }],
    },
    { name: "tally.read", effect: "read", summary: "How many there are, and the goal", params: [], result: "json", examples: [{ op: "tally.read" }] },
  ],
  tasks: [{ name: "count-to-the-goal", summary: "Count, then see how far it is", doc: "tally.add answers `undo`.", steps: [{ op: "tally.add", by: 2 }, { op: "tally.read" }] }],
});
