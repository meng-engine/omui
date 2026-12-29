// omui.ui.base:marks — the parts a participant's marks are drawn of (D-419, D-522): the pointer's figure, a frame's line,
// a name and the place it stands in without covering what it should not. The presence draws with them; so does what shows
// participants' acts over time (workbench.view), so that a mark looks the same whoever draws it.
export module omui.ui.base:marks;

import std;
import omui.core;
import omui.view;
import meng.agent;
import mrender.vector;
import :parts;
import :actors;

export namespace omui::marks {

[[nodiscard]] float overlap(const Rect& a, const Rect& b);
[[nodiscard]] std::string_view who(std::string_view actor);  // "ada" of "agent:ada"
[[nodiscard]] Color faded(Color ink, double opacity);
[[nodiscard]] Point point_of(hanim::Vec2 at);

// The one mark that says a participant's name, of those `says` lets say it: the pointer, else where it types, else
// what it has selected, else what it holds; the others are the colour alone.
void name_one(std::span<ParticipantMark> marks, const std::function<bool(const ParticipantMark&)>& says);

// A recipe's pose about a point, and what is drawn in it.
[[nodiscard]] mlibs::geom::Affine posed(const hanim::PresencePose& pose, Point about);
template <class Draw>
void with_pose(mrender::DisplayList& out, const hanim::PresencePose& pose, Point about, Draw&& draw) {
    if (pose == hanim::PresencePose{}) return std::invoke(draw);
    out.push_transform(posed(pose, about));
    std::invoke(draw);
    out.pop_transform();
}

// A frame's line, as much of it as is drawn.
void paint_frame(mrender::DisplayList& out, const Theme& theme, const MarkStyle& style, Color ink, const Rect& frame, const hanim::RecipePose& look, float width);
// A pointer's figure with its hot spot at `at`, held as `pose` says; `dot`: how far it has become the dot it is at rest.
void paint_figure(mrender::DisplayList& out, const Theme& theme, const MarkStyle& style, Color ink, Point at, const hanim::PresencePose& pose, float opacity, float dot);
[[nodiscard]] Color mark_ink(const Theme& theme, const MarkStyle& style, std::size_t hue);

// A pill of a size at a place, kept within what is painted on.
[[nodiscard]] Rect within(const PaintContext& ctx, float x, float y, Size size);
// Where a pill of a size stands beside `subject`: `first`, where it would rather be, then above, below, right or left of
// it, the first that lies within what is painted on and covers nothing it should not; else the one that covers least, as
// much farther off as it is large where every place beside it covers half the pill or more.
[[nodiscard]] Rect beside(const PaintContext& ctx, const Rect& subject, Size size, const std::vector<Rect>* taken, std::span<const Rect> avoid, const Rect* first = nullptr);

// A name's label, shaped: its pill's size; and the name drawn.
[[nodiscard]] Size name_size(PaintContext& ctx, parts::Label& label, std::string text);
void paint_name(PaintContext& ctx, parts::Label& label, std::string_view id, const MarkStyle& words, Color ink, const Rect& pill, double opacity);
[[nodiscard]] std::string pointing_words(const ParticipantMark& mark);

// The piece of work one is at: what they said they are about to do, until it is done; else what they changed, for as
// long as the place is theirs (D-488: half a minute from the last change) — no one knows more of one who thinks than
// where, what for, and how long since (D-486). None where it waits for a person's answer or gave the work back.
struct Work {
    double           since = 0;   // when they said it, or last did something
    double           until = 0;   // at most
    std::string_view words;
};
[[nodiscard]] std::optional<Work> work_of(const AgentPresenceState& now, double time);
// What one is doing, in a few words beside their name (D-470): the work they are at and how long that is; what they
// did, or the action's own word, for a moment. `again`: when it is another.
// `counted_after`: from when the seconds are said, where the ring does not already show that it goes on.
[[nodiscard]] std::string doing_words(const AgentPresenceState& now, double time, double& again, double counted_after = 5);
// The ring round the pointer of one at work: it breathes, on the clock of their work (as drawn once where nothing moves).
void paint_work(mrender::DisplayList& out, Color ink, Point at, double elapsed, float opacity);

// Corners round a thing pointed at whole, no point of it known: a little outside; and how long an arm of them is.
[[nodiscard]] Rect corners_of(const Rect& box);
[[nodiscard]] float arm_of(const Rect& box);

}  // namespace omui::marks
