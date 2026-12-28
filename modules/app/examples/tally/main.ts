// tally's code: a count, what changes it, and what is kept of it. Its view shows `own`, which is what `state` says.
import { operation, state } from "omui/app";

let now = { count: 0, goal: 10 };
state(() => now, (kept: typeof now) => { now = kept; });

const counts = (by: number) => {
  now = { ...now, count: Math.max(0, now.count + by) };
  return now;
};
operation("tally.add", (asked: { by?: number }) => {
  const before = now.count;
  const { count, goal } = counts(asked.by ?? 1);
  return { count, goal, undo: { op: "tally.add", by: before - count }, changed: [{ at: "count", property: "value", value: count }] };
});
operation("tally.reset", () => {
  const before = now.count;
  counts(-before);
  return { count: 0, goal: now.goal, undo: { op: "tally.add", by: before }, changed: [{ at: "count", property: "value", value: 0 }] };
});
operation("tally.read", () => now);
