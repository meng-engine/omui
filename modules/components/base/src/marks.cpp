// The parts a participant's marks are drawn of (marks.cppm).
module omui.ui.base;

import std;
import omui.core;
import omui.view;
import meng.agent;
import mrender.vector;

namespace omui::marks {

float overlap(const Rect& a, const Rect& b) {
    const float width = std::min(a.right(), b.right()) - std::max(a.x, b.x), height = std::min(a.bottom(), b.bottom()) - std::max(a.y, b.y);
    return width > 0 && height > 0 ? width * height : 0;
}

std::string_view who(std::string_view actor) {
    const auto colon = actor.find(':');
    return colon == std::string_view::npos ? actor : actor.substr(colon + 1);
}

void name_one(std::span<ParticipantMark> marks, const std::function<bool(const ParticipantMark&)>& says) {
    ParticipantMark* named = nullptr;
    for (const MarkKind kind : {MarkKind::pointer, MarkKind::focus, MarkKind::selection, MarkKind::claim}) {
        const auto found = std::ranges::find_if(marks, [&](const ParticipantMark& one) { return one.kind == kind && says(one); });
        if (found != marks.end()) {
            named = &*found;
            break;
        }
    }
    for (ParticipantMark& one : marks) one.named = &one == named;
}

Color faded(Color ink, double opacity) { return opacity >= 1 ? ink : ink.with_alpha(ink.a * static_cast<float>(std::max(0.0, opacity))); }
Point point_of(hanim::Vec2 at) { return {static_cast<float>(at.x), static_cast<float>(at.y)}; }

mlibs::geom::Affine posed(const hanim::PresencePose& pose, Point about) {
    using mlibs::geom::Affine;
    Affine out = Affine::translate(about.x + static_cast<float>(pose.offset.x), about.y + static_cast<float>(pose.offset.y));
    if (pose.rotation != 0) out = out * Affine::rotation(static_cast<float>(hanim::dm::cos(pose.rotation)), static_cast<float>(hanim::dm::sin(pose.rotation)));
    return out * Affine::scale(static_cast<float>(pose.scale.x), static_cast<float>(pose.scale.y)) * Affine::translate(-about.x, -about.y);
}

void paint_frame(mrender::DisplayList& out, const Theme& theme, const MarkStyle& style, Color ink, const Rect& frame, const hanim::RecipePose& look, float width) {
    const Color seen = faded(ink, look.opacity);
    if (seen.a <= 0 || look.to <= look.from || frame.width <= 0 || frame.height <= 0) return;
    with_pose(out, look.pose, frame.center(), [&] {
        if (style.dash.empty() && look.from <= 0 && look.to >= 1) return out.stroke_round_rect(frame, theme.radii(style.radius), width, mrender::Paint::solid(seen));
        mrender::Path path;
        path.add_rounded_rect(frame, theme.radii(style.radius));
        out.stroke_path(path, {.width = width, .dashes = style.dash, .trim_start = static_cast<float>(look.from), .trim_end = static_cast<float>(look.to)},
                        mrender::Paint::solid(seen));
    });
}

void paint_figure(PaintContext& ctx, const MarkStyle& style, Color ink, Point at, const hanim::PresencePose& pose, float opacity, float dot) {
    mrender::DisplayList& out = ctx.list;
    const MarkFigure& figure = style.figure;
    const Color edge = ctx.theme.color(figure.edge_color, Color::white());
    const std::optional<mrender::Path> shape = figure.path.empty() ? std::nullopt : parts::shape_of(figure.path);
    const std::optional<mrender::ImageRef> picture = shape ? std::nullopt : stored_image(ctx.services.images(), figure.picture);
    if (!shape && !picture) dot = 1;
    if (dot < 1) {
        const float left = opacity * (1 - dot);
        const float size = 1 - 0.5f * dot;
        with_pose(out, pose, at, [&] {
            out.push_transform(mlibs::geom::Affine::translate(at.x, at.y) * mlibs::geom::Affine::scale(size, size) * mlibs::geom::Affine::translate(-figure.hot.x, -figure.hot.y));
            if (picture) {  // in its own colours
                const auto* const drawn = ctx.services.images().get(*picture);
                out.draw_image(*picture, {0, 0, static_cast<float>(drawn->width()), static_cast<float>(drawn->height())}, {0, 0, figure.box.width, figure.box.height}, mrender::Sampling::linear, left);
            } else {
                if (figure.edge > 0) out.stroke_path(*shape, {.width = 2 * figure.edge, .join = mrender::LineJoin::round}, mrender::Paint::solid(faded(edge, left)));
                out.fill_path(*shape, mrender::FillRule::nonzero, mrender::Paint::solid(faded(ink, left)));
            }
            out.pop_transform();
        });
    }
    if (dot > 0) {
        mrender::Path round;
        round.add_circle(at, 4);
        if (figure.edge > 0) out.stroke_path(round, {.width = 2 * figure.edge}, mrender::Paint::solid(faded(edge, opacity * dot)));
        out.fill_path(round, mrender::FillRule::nonzero, mrender::Paint::solid(faded(ink, opacity * dot)));
    }
}

Color mark_ink(const Theme& theme, const MarkStyle& style, std::size_t hue) {
    return style.color.empty() ? agent_ink(theme, hue) : theme.color(style.color, agent_ink(theme, hue));
}

Rect within(const PaintContext& ctx, float x, float y, Size size) {
    return {std::clamp(x, 0.0f, std::max(0.0f, ctx.size.width - size.width)), std::clamp(y, 0.0f, std::max(0.0f, ctx.size.height - size.height)), size.width, size.height};
}
// How much a pill covers of what it should not: what it names, the names taken, the page's words and its controls. What
// the subject lies on — a picture it is a part of — is not covered by a name in it: the name stays there with it, and
// what of it is outside lies over something else.
float covers(const PaintContext& ctx, const Rect& pill, const Rect& subject, const std::vector<Rect>* taken, std::span<const Rect> avoid) {
    const Rect origin = ctx.services.bounds(ctx.node);
    const auto lies_on = [&](const Rect& other) {  // (one a few names tall at least: a button's or a row's own words are covered)
        return other.height > 3 * pill.height && other.width * other.height > 4 * subject.width * subject.height && other.x <= subject.x && other.y <= subject.y && other.right() >= subject.right() && other.bottom() >= subject.bottom();
    };
    float covered = overlap(pill, subject) * 4;
    const Rect* ground = nullptr;
    for (const Rect& other : avoid) {
        if (!lies_on(other)) covered += overlap(pill, other);
        else if (!ground || other.width * other.height < ground->width * ground->height) ground = &other;
    }
    if (ground) covered += pill.width * pill.height - overlap(pill, *ground);
    if (taken)
        for (const Rect& other : *taken) covered += overlap(pill, other) * 4;
    for (const float x : {0.1f, 0.5f, 0.9f})
        for (const float y : {0.2f, 0.8f}) {
            const Point at{pill.x + pill.width * x, pill.y + pill.height * y};
            if (!(ground && ground->contains(at)) && ctx.services.control_at({origin.x + at.x, origin.y + at.y})) covered += pill.width * pill.height / 6;
        }
    return covered;
}
Rect beside(const PaintContext& ctx, const Rect& subject, Size size, const std::vector<Rect>* taken, std::span<const Rect> avoid, const Rect* first) {
    constexpr float gap = 2;
    const float middle = subject.y + (subject.height - size.height) / 2, down = size.height + gap, across = size.width + gap;
    // What is most of the window has no place beside it that is about it: within, at its corner.
    if (!first && subject.width * subject.height > 0.5f * ctx.size.width * ctx.size.height) return within(ctx, subject.x + 6, subject.y + 6, size);
    constexpr std::size_t near = 5;
    const std::array<Rect, 9> sides{first ? *first : Rect{},
                                    within(ctx, subject.x, subject.y - down, size), within(ctx, subject.x, subject.bottom() + gap, size),
                                    within(ctx, subject.right() + gap, middle, size), within(ctx, subject.x - across, middle, size),
                                    within(ctx, subject.x, subject.y - 2 * down, size), within(ctx, subject.x, subject.bottom() + gap + down, size),
                                    within(ctx, subject.right() + gap + across, middle, size), within(ctx, subject.x - 2 * across, middle, size)};
    Rect pill;
    float least = std::numeric_limits<float>::infinity();
    for (std::size_t index = first ? 0 : 1; index < sides.size(); ++index) {
        const float covered = covers(ctx, sides[index], subject, taken, avoid) + (index < near ? 0 : size.width * size.height / 2);
        if (covered < least) least = covered, pill = sides[index];
        if (covered == 0) break;
    }
    return pill;
}

Size name_size(PaintContext& ctx, parts::Label& label, std::string text) {
    label.set_style("caption");
    label.set_max_lines(1);
    label.set_text(std::move(text));
    const Size size = label.measure(ctx.services, ctx.theme.color("on_accent", Color::white()));
    return {size.width + 10, size.height + 4};
}
void paint_name(PaintContext& ctx, parts::Label& label, std::string_view id, const MarkStyle& words, Color ink, const Rect& pill, double opacity) {
    const Theme& theme = ctx.theme;
    ctx.part({.role = "label", .id = id, .allocation = pill}, [&] {
        ctx.list.fill_round_rect(pill, CornerRadii::all(words.radius), mrender::Paint::solid(faded(words.color.empty() ? ink : theme.color(words.color, ink), opacity)));
        label.paint(ctx, {pill.x + 5, pill.y + 2}, faded(theme.color("on_accent", Color::white()), opacity));
    });
}

std::string pointing_words(const ParticipantMark& mark) {
    return mark.doing.empty() ? std::string(who(mark.participant)) : std::format("{} · {}", who(mark.participant), mark.doing);
}

// Words cut to so many columns (a wide letter two), at a word's end where one is near.
std::string brief(std::string_view words, int most) {
    const auto wide = [](char32_t letter) { return letter >= 0x1100 && (letter <= 0x115F || (letter >= 0x2E80 && letter <= 0xA4CF) || (letter >= 0xAC00 && letter <= 0xD7A3) || (letter >= 0xF900 && letter <= 0xFAFF) || (letter >= 0xFE30 && letter <= 0xFE6F) || (letter >= 0xFF00 && letter <= 0xFF60)); };
    words = words.substr(0, words.find('\n'));
    int columns = 0;
    std::size_t at = 0, word = 0;
    while (at < words.size()) {
        const auto lead = static_cast<unsigned char>(words[at]);
        const std::size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        char32_t letter = length == 1 ? lead : lead & (0x7Fu >> length);
        for (std::size_t next = 1; next < length && at + next < words.size(); ++next) letter = letter << 6 | (static_cast<unsigned char>(words[at + next]) & 0x3Fu);
        columns += wide(letter) ? 2 : 1;
        if (columns > most) {
            std::string_view kept = words.substr(0, word > at / 2 ? word : at);
            while (kept.ends_with(' ') || kept.ends_with(',') || kept.ends_with(':') || kept.ends_with(';')) kept.remove_suffix(1);
            return std::format("{}…", kept);
        }
        if (words[at] == ' ') word = at;
        at += length;
    }
    return std::string(words);
}

constexpr double said_for = 4, given_up = 600;  // seconds

std::optional<Work> work_of(const AgentPresenceState& now, double time) {
    if (now.note && now.note->under_way)
        return time < now.note->at + given_up ? std::optional<Work>({now.note->at, now.note->at + given_up, now.note->text}) : std::nullopt;
    const meng::agent::Claim* held = nullptr;
    for (const meng::agent::Claim& one : now.claims)
        if (one.kind == meng::agent::ClaimKind::work && one.until > time && (!held || one.until > held->until)) held = &one;
    if (!held || now.asking) return std::nullopt;
    const double did = std::max(held->since, now.now ? now.now->at : 0);
    if (now.note && now.note->hands_back && now.note->at >= did) return std::nullopt;
    return Work{did, held->until, held->intent};
}

std::string doing_words(const AgentPresenceState& now, double time, double& again, double counted_after) {
    constexpr int most = 34;  // columns
    const auto until = [&](double due) {
        if (time < due) again = std::min(again, due);
        return time < due;
    };
    // What they did a moment ago: said, else the action's own word.
    std::string did;
    if (now.note && !now.note->hands_back && !now.note->under_way && until(now.note->at + said_for)) did = brief(now.note->text, most);
    else if (now.now && !now.now->action.empty() && until(now.now->at + said_for)) did = now.now->action;
    const std::optional<Work> work = work_of(now, time);
    if (!work) return did;
    const double spent = time - work->since;
    again = std::min({again, work->until, work->since + std::max(counted_after, std::floor(spent) + 1)});
    std::string words = (now.note && now.note->under_way) || did.empty() ? brief(work->words, most) : std::move(did);
    if (spent < counted_after) return words;
    return words.empty() ? std::format("{:.0f} s", std::floor(spent)) : std::format("{} · {:.0f} s", words, std::floor(spent));
}

void paint_work(mrender::DisplayList& out, Color ink, Point at, double elapsed, float opacity) {
    static const hanim::Recipe breath = hanim::Recipe::named("breathe", 0.22, hanim::seconds(1.8)).value_or(hanim::Recipe{});
    const float grown = static_cast<float>(breath.at(hanim::seconds(elapsed)).pose.scale.x), radius = 11 * grown;
    out.stroke_round_rect({at.x - radius, at.y - radius, 2 * radius, 2 * radius}, CornerRadii::all(radius), 2, mrender::Paint::solid(faded(ink, opacity * (0.75f - 1.6f * (grown - 1)))));
}

constexpr float outside = 5;
Rect corners_of(const Rect& box) { return {box.x - outside, box.y - outside, box.width + 2 * outside, box.height + 2 * outside}; }
float arm_of(const Rect& box) { return std::clamp(std::min(box.width, box.height) * 0.3f, 6.0f, 14.0f); }

}  // namespace omui::marks
