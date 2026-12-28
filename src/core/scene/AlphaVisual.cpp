#include "core/scene/AlphaVisual.h"

#include "core/chart/alpha/AlphaMedia.h"

#include "core/scene/PreviewFrameState.h"
#include "core/scene/PreviewSpriteDescriptor.h"

#include <QImageReader>
#include <QHash>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace miacode::preview::scene {
namespace {

using namespace miacode::alpha;
using std::numbers::pi;

constexpr double epsilon = 1e-7;
constexpr double scaleDistance = 2.5;
constexpr double pixelsPerUnit = miacode::preview_gameplay::kLogicalDistanceEdge / 4.8;

double bounceOut(double t)
{
    if (t < 1 / 2.75) return 7.5625 * t * t;
    if (t < 2 / 2.75) { t -= 1.5 / 2.75; return 7.5625 * t * t + 0.75; }
    if (t < 2.5 / 2.75) { t -= 2.25 / 2.75; return 7.5625 * t * t + 0.9375; }
    t -= 2.625 / 2.75;
    return 7.5625 * t * t + 0.984375;
}

// MajdataCore NoteValueTransition (GPL-3.0). Back/elastic may overshoot;
// clamp only the properties with a bounded output, not the interpolation.
double progress(const Curve& curve, double elapsed)
{
    if (curve.duration <= 0 || elapsed >= curve.duration) return 1;
    if (elapsed <= 0) return 0;
    const double t = elapsed / curve.duration;
    const auto& f = curve.easing;
    if (f == u"linear") return t;
    if (f == u"smoothstep") return t * t * (3 - 2 * t);
    if (f == u"smootherstep") return t * t * t * (t * (6 * t - 15) + 10);
    if (f == u"sineinout") return (1 - std::cos(pi * t)) / 2;
    if (f == u"elasticinout") {
        const double wave = std::sin((20 * t - 11.125) * 2 * pi / 4.5) / 2;
        return t < .5 ? -std::exp2(20 * t - 10) * wave : 1 + std::exp2(10 - 20 * t) * wave;
    }
    const bool both = f.endsWith(u"inout");
    const auto easeIn = [&](double x) {
        if (f.startsWith(u"ease")) return std::pow(x, curve.power);
        if (f.startsWith(u"sine")) return 1 - std::cos(pi * x / 2);
        if (f.startsWith(u"expo")) return std::exp2(10 * x - 10);
        if (f.startsWith(u"circ")) return 1 - std::sqrt(1 - x * x);
        if (f.startsWith(u"bounce")) return 1 - bounceOut(1 - x);
        if (f.startsWith(u"elastic"))
            return -std::exp2(10 * x - 10) * std::sin((10 * (1 - x) - .75) * 2 * pi / 3);
        const double back = both ? 2.5949095 : 1.70158;
        return x * x * ((back + 1) * x - back);
    };
    if (both) return t < .5 ? easeIn(2 * t) / 2 : 1 - easeIn(2 - 2 * t) / 2;
    return f.endsWith(u"in") ? easeIn(t) : 1 - easeIn(1 - t);
}

double scalar(const Event* event, double time, double fallback = 1)
{
    if (!event) return fallback;
    const auto& c = event->curve;
    return std::lerp(c.from.x, c.to.x, progress(c, time - event->second));
}

using Track = QVector<const Event*>;
using Tracks = QHash<quint64, Track>;

quint64 key(int stream, Kind kind, Target type)
{
    return (quint64(stream) << 16) | (quint64(kind) << 8) | quint64(type);
}

const Event* lookup(const Tracks& tracks, int stream, Kind kind, Target type, double second)
{
    auto found = tracks.constFind(key(stream, kind, type));
    if (found == tracks.cend()) return nullptr;
    const auto& entries = found.value();
    const auto it = std::upper_bound(entries.begin(), entries.end(), second + epsilon,
        [](double t, const Event* e) { return t < e->second; });
    return it == entries.begin() || (*std::prev(it))->reset ? nullptr : *std::prev(it);
}

const Event* resolve(const Tracks& tracks, NoteKey note, Kind kind, double second, bool global)
{
    const auto at = [&](Target t) { return lookup(tracks, note.stream, kind, t, second); };
    const bool color = kind == Kind::Color || kind == Kind::ColorV;
    if (global) {
        if (note.mine && color) return nullptr;
        if (note.type == Target::BlockArea && kind != Kind::Hs) return nullptr;
        if (note.type == Target::Slide && (kind == Kind::Hs || kind == Kind::Size || kind == Kind::SizeV))
            return nullptr;
        if ((note.type == Target::Slide || note.type == Target::SlideStar)
            && (kind == Kind::Angle || kind == Kind::AngleV)) return nullptr;
        return at(Target::Global);
    }
    if (note.mine) {
        const auto* event = at(Target::Mine);
        if (event || color) return event;
    }
    if (note.isBreak)
        if (auto* event = at(Target::Break)) return event;
    if (note.each)
        if (auto* event = at(Target::Each)) return event;
    if (auto* event = at(note.type)) return event;
    return color && note.type == Target::Star ? at(Target::Tap) : nullptr;
}

struct Knot {
    double time, speed, slope, area;
};

// Integral of piecewise linear velocity. Split at zeroes as well as events:
// each segment is then monotonic, including in a rewind.
struct Scroll {
    QVector<Knot> points;

    const Knot& at(double time) const
    {
        const auto it = std::upper_bound(points.begin(), points.end(), time,
            [](double t, const Knot& p) { return t < p.time; });
        return it == points.begin() ? points.front() : *std::prev(it);
    }

    double integral(double time) const
    {
        const auto& p = at(time);
        const double dt = time - p.time;
        return p.area + dt * (p.speed + .5 * p.slope * std::max(dt, 0.0));
    }

    double velocity(double time) const
    {
        const auto& p = at(time);
        return p.speed + p.slope * std::max(0.0, time - p.time);
    }

    double direction(double time) const
    {
        if (const auto speed = velocity(time); std::abs(speed) > epsilon) return std::copysign(1., speed);
        for (auto i = points.crbegin(); i != points.crend(); ++i) {
            if (i->time < time && std::abs(i->speed) > epsilon) return std::copysign(1., i->speed);
        }
        return 1;
    }

    template<class Evaluate>
    void bake(QVector<double> boundaries, Evaluate value)
    {
        std::sort(boundaries.begin(), boundaries.end());
        boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());
        for (int i = 0; i < boundaries.size(); ++i) {
            const double time = boundaries[i];
            const double end = boundaries.value(i + 1, time);
            const double v = value(time, time);
            const double slope = end > time ? (value(time, end) - v) / (end - time) : 0;
            const double area = points.isEmpty() ? 0 : integral(time);
            points.append({time, v, slope, area});
            if (slope == 0) continue;
            const double zero = time - v / slope;
            if (zero > time + epsilon && zero < end - epsilon)
                points.append({zero, 0, slope, integral(zero)});
        }
    }

    // Find a crossing once during scene preparation. Once uses the first
    // one, while per-note gradients start at the last visible approach.
    double crossing(double judge, double distance, double speed, bool first) const
    {
        if (std::abs(speed) < epsilon) return first ? std::min(judge, -2.) : judge;
        const double threshold = integral(judge) - distance / speed;
        const auto reached = [&](double time) { return (integral(time) - threshold) * speed >= -epsilon; };
        double answer = judge;
        double start = std::min(-2., judge);
        bool before = reached(start);
        if (before && first) return start;
        for (int i = 0; i <= points.size(); ++i) {
            const double end = i < points.size() ? std::min(judge, points[i].time) : judge;
            if (end <= start) continue;
            const bool after = reached(end);
            if (!before && after) {
                double lo = start, hi = end;
                for (int n = 0; n < 36; ++n) {
                    const double mid = (lo + hi) * .5;
                    if (reached(mid)) hi = mid;
                    else lo = mid;
                }
                answer = hi;
                if (first) return answer;
            }
            if (end >= judge) break;
            start = end;
            before = after;
        }
        return answer;
    }
};

Scroll makeScroll(const Tracks& tracks, int stream, Target type)
{
    QVector<double> times{0};
    for (const auto target : {Target::Global, type}) {
        if (target == Target::Global && type == Target::Slide) continue;
        const auto events = tracks.value(key(stream, Kind::Sv, target));
        for (const auto* event : events) {
            times.append(event->second);
            const int steps = event->curve.easing == u"linear" ? 1 : 128;
            if (event->curve.duration > 0)
                for (int i = 1; i <= steps; ++i)
                    times.append(event->second + event->curve.duration * i / steps);
        }
    }
    Scroll scroll;
    scroll.bake(times, [&](double at, double t) {
        auto* event = lookup(tracks, stream, Kind::Sv, type, at);
        if (!event && type != Target::Slide) event = lookup(tracks, stream, Kind::Sv, Target::Global, at);
        return scalar(event, t);
    });
    return scroll;
}

struct Motion {
    std::shared_ptr<const Scroll> scroll;
    std::shared_ptr<const Scroll> slide;
    double hs = 1, spawn = 1.225, destroy = 4.8, bounce = 0, direction = 1;
    bool once = false;
    double visible = 0, appearance = 0, crossed = 0, tailCrossed = 0;
    double touchDuration = 0;
    PreviewSlideTrackTiming track;
};

}  // namespace

class AlphaScene
{
public:
    explicit AlphaScene(const PreviewFrameState& state);
    const Motion* motion(const TimelineNoteMarker& marker) const
    {
        if (marker.parseOrder < 0 || marker.parseOrder >= motions.size()) return nullptr;
        return &motions.at(marker.parseOrder);
    }

    QVector<Event> events;
    Tracks tracks;
    QHash<QString, QImage> images;
    QVector<int> carriers;
    QVector<Motion> motions;
    double ringSpeed = 0;
};

namespace {

void birthCurve(Motion& motion, const TimelineNoteMarker& note, const Curve& hs, double distance)
{
    // Solve for the birth time before baking the product of the global
    // scroll curve and the per-note HS transition (SvController).
    const auto& source = *motion.scroll;
    const double judge = note.second;
    const auto value = [&](double elapsed) {
        return std::lerp(hs.from.x, hs.to.x, progress(hs, elapsed));
    };
    const auto integral = [&](double start) {
        const double dt = (judge - start) / 64;
        double sum = 0;
        for (int i = 0; i < 64; ++i) {
            const double at = start + (i + .5) * dt;
            sum += source.velocity(at) * value(at - start) * dt;
        }
        return sum;
    };
    const double sign = std::copysign(1., hs.from.x == 0 ? hs.to.x : hs.from.x) * source.direction(judge);
    const auto reached = [&](double t) { return integral(t) * sign >= distance; };
    double lo = judge - std::max(.01, judge - motion.appearance);
    for (int i = 0; i < 24 && !reached(lo); ++i) lo = judge - 2 * (judge - lo);
    if (reached(lo)) {
        double hi = judge;
        for (int i = 0; i < 28; ++i) {
            const double mid = (hi + lo) / 2;
            if (reached(mid)) lo = mid;
            else hi = mid;
        }
        motion.appearance = (hi + lo) / 2;
    }
    const double start = motion.appearance;
    const double end = std::max(judge, note.endSecond) + .15;
    QVector<double> times{start, judge, end};
    for (const auto& p : source.points)
        if (p.time > start && p.time < end) times.append(p.time);
    for (int i = 1; i <= 128; ++i) {
        const double t = start + hs.duration * i / 128;
        if (t < end) times.append(t);
    }
    auto product = std::make_shared<Scroll>();
    product->bake(times, [&](double at, double t) {
        return source.velocity(at == t ? t : std::nextafter(t, at)) * value(t - start);
    });
    motion.scroll = product;
    motion.hs = 1;
    motion.visible = start;
}

const Motion* motionOf(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    return state.alphaScene ? state.alphaScene->motion(marker) : nullptr;
}

}  // namespace

AlphaScene::AlphaScene(const PreviewFrameState& state)
    : events(state.alphaEvents)
{
    ringSpeed = 107.25 / (71.4184491 * std::pow(state.render.tapFlowSpeed + .9975, -.985558604));
    for (const auto& event : std::as_const(events)) {
        if (event.kind <= Kind::AngleV)
            tracks[key(event.stream, event.kind, event.target)].append(&event);
    }
    QHash<quint64, std::shared_ptr<const Scroll>> curves;
    for (int index = 0; index < state.noteMarkers.size(); ++index) {
        const auto& marker = state.noteMarkers.at(index);
        if (marker.borrowedPath) carriers.append(index);
        for (const auto& relative : {marker.headImagePath, marker.trackImagePath}) {
            if (relative.isEmpty() || images.contains(relative)) continue;
            const auto file = alpha::mediaFile(state.chartDirectory, relative);
            if (file.isEmpty()) continue;
            QImageReader reader(file);
            reader.setAutoTransform(true);
            images.insert(relative, reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied));
        }
        if (marker.parseOrder < 0) continue;
        if (marker.parseOrder >= motions.size()) motions.resize(marker.parseOrder + 1);
        auto& motion = motions[marker.parseOrder];
        const auto note = noteKey(marker);
        const bool touch = note.type == Target::Touch || note.type == Target::TouchHold || note.type == Target::BlockArea;
        const auto find = [&](Kind kind, NoteKey target) {
            if (const auto* typed = resolve(tracks, target, kind, marker.second, false)) return typed;
            return resolve(tracks, target, kind, marker.second, true);
        };
        const auto attr = [&](Kind kind, double fallback) {
            const auto* event = find(kind, note);
            return event ? event->curve.to.x : fallback;
        };
        const auto curveFor = [&](Target type) {
            const auto id = key(note.stream, Kind::Sv, type);
            auto& curve = curves[id];
            if (!curve) curve = std::make_shared<Scroll>(makeScroll(tracks, note.stream, type));
            return curve;
        };
        const auto has = [&](Target type) { return tracks.contains(key(note.stream, Kind::Sv, type)); };
        const auto type = note.mine && has(Target::Mine) ? Target::Mine
            : note.isBreak && has(Target::Break) ? Target::Break
            : note.each && has(Target::Each) ? Target::Each : note.type;
        motion.scroll = curveFor(type);
        const double judge = marker.second;
        if (const auto* hs = find(Kind::Hs, note)) motion.hs = hs->curve.from.x;
        const auto physicalDistance = [&] {
            if (touch) return 3.209385682 * std::pow(state.render.touchFlowSpeed, -.9549621752);
            return (std::abs(motion.destroy - motion.spawn) + scaleDistance) / ringSpeed;
        };
        if (touch) {
            const double speed = std::abs(motion.hs * state.render.touchFlowSpeed);
            motion.touchDuration = 3.209385682 * std::pow(std::max(.0001, speed), -.9549621752);
            motion.visible = motion.scroll->crossing(judge, motion.touchDuration, 1, true);
            motion.appearance = motion.scroll->crossing(judge, motion.touchDuration, 1, false);
        } else {
            motion.spawn = attr(Kind::Spawn, 1.225);
            motion.destroy = attr(Kind::Destroy, 4.8);
            motion.once = attr(Kind::SpawnMode, 0) != 0;
            motion.bounce = attr(Kind::Bounce, 0);
            motion.visible = motion.scroll->crossing(judge, physicalDistance(), motion.hs, true);
            motion.appearance = motion.scroll->crossing(judge, physicalDistance(), motion.hs, false);
        }
        if (const auto* hs = find(Kind::Hs, note); hs && !hs->curve.easing.isEmpty()) {
            birthCurve(motion, marker, hs->curve, physicalDistance());
            if (touch) motion.touchDuration = physicalDistance();
        }
        if (motion.once) {
            const double length = std::abs(motion.destroy - motion.spawn);
            motion.crossed = motion.scroll->crossing(judge, length, ringSpeed * motion.hs, true);
            motion.tailCrossed = motion.scroll->crossing(marker.endSecond, length, ringSpeed * motion.hs, true);
        }
        if (motion.bounce > 0) {
            motion.direction = motion.scroll->direction(judge) * std::copysign(1., motion.hs);
            motion.visible = motion.scroll->crossing(judge, motion.bounce, motion.hs * motion.direction, true);
            motion.appearance = motion.visible;
        }
        if (marker.borrowedPath) motion.visible = motion.appearance = marker.second;
        if (marker.borrowedPath || marker.type == u"slide" || marker.type == u"wifi") {
            const auto* hs = find(Kind::Hs, noteKey(marker, Target::Slide));
            const double speed = ringSpeed * std::abs(hs ? hs->curve.from.x : 1.);
            const double lead = speed < .0001 ? 0 : 3.926913 / speed;
            motion.track = {lead, std::max(0., lead - .2)};
            if (has(Target::Slide)) motion.slide = curveFor(Target::Slide);
        }
    }
}

std::shared_ptr<const AlphaScene> prepareAlphaScene(const PreviewFrameState& state)
{
    return std::make_shared<AlphaScene>(state);
}

const QImage* alphaImage(const PreviewFrameState& state, const QString& path)
{
    if (path.isEmpty() || !state.alphaScene) return nullptr;
    const auto& images = state.alphaScene->images;
    const auto found = images.constFind(path);
    return found == images.cend() || found->isNull() ? nullptr : &found.value();
}

const QVector<int>& alphaCarrierIndices(const PreviewFrameState& state)
{
    static const QVector<int> empty;
    return state.alphaScene ? state.alphaScene->carriers : empty;
}

double alphaHoldLength(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    const auto* m = motionOf(state, marker);
    if (!m) return 0;
    const auto delta = m->scroll->integral(marker.second + marker.carrierHoldSeconds)
                     - m->scroll->integral(marker.second);
    return std::abs(delta * m->hs * state.alphaScene->ringSpeed * pixelsPerUnit);
}

bool alphaSlideBackward(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    const auto* m = motionOf(state, marker);
    return m && m->slide && m->slide->velocity(state.playheadSeconds) < 0;
}

double alphaAppearance(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    if (const auto* m = motionOf(state, marker)) return m->appearance;
    return marker.second;
}

double alphaVisibleStart(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    if (const auto* m = motionOf(state, marker)) return m->visible;
    return marker.second;
}

double alphaDestroyDistance(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    if (const auto* motion = motionOf(state, marker)) return motion->destroy * pixelsPerUnit;
    return miacode::preview_gameplay::kLogicalDistanceEdge;
}

TapApproachSample alphaRing(const PreviewFrameState& state, const TimelineNoteMarker& marker, bool tail)
{
    const auto* m = motionOf(state, marker);
    if (!m) return {};
    const double now = state.playheadSeconds;
    const double target = tail ? marker.endSecond : marker.second;
    if (now >= target && (!marker.fakeHead || marker.type == u"hold")) return {m->destroy * pixelsPerUnit, 1};
    const double delta = m->scroll->integral(now) - m->scroll->integral(target);
    const double sign = m->destroy < m->spawn ? -1. : 1.;
    if (m->bounce > 0 && !tail && now < target) {
        const double t = 1 + m->direction * m->hs * delta / m->bounce;
        if (now < m->visible || (t < -epsilon && !m->once)) return {};
        const double radius = m->destroy - m->direction * (m->destroy - m->spawn) * 4 * t * (1 - t);
        return {radius * pixelsPerUnit, 1};
    }
    const double radius = m->destroy + sign * state.alphaScene->ringSpeed * m->hs * delta;
    const double distance = (radius - m->spawn) * sign;
    if (distance >= 0 || (m->once && now >= (tail ? m->tailCrossed : m->crossed)))
        return {radius * pixelsPerUnit, 1};
    return {m->spawn * pixelsPerUnit, std::clamp(1. + distance / scaleDistance, 0., 1.)};
}

double alphaTouchWarningProgress(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    const auto* m = motionOf(state, marker);
    if (!m || m->touchDuration <= 0) return -1;
    if (std::abs(m->hs) <= epsilon) return 1;
    const double distance = std::abs(m->scroll->integral(state.playheadSeconds) - m->scroll->integral(marker.second));
    return 1 - distance / m->touchDuration;
}

double alphaTouchDelta(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    if (state.playheadSeconds >= marker.second) {
        if (marker.fakeHead && marker.type == u"touch" && state.playheadSeconds <= marker.second + .15) return -epsilon;
        return state.playheadSeconds - marker.second;
    }
    const double t = alphaTouchWarningProgress(state, marker);
    const auto* m = motionOf(state, marker);
    const auto timing = previewTouchTimingForFlowSpeed(state.render.touchFlowSpeed);
    if (!m || t <= 0) return -timing.durationSeconds;
    return std::min(-epsilon, (m->hs < 0 ? -t : t - 1) * timing.durationSeconds);
}

PreviewSlideTrackTiming alphaTrackTiming(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    if (const auto* m = motionOf(state, marker)) return m->track;
    return previewSlideTrackTimingForEffectiveFlowSpeed(state.render.tapFlowSpeed * marker.hsMultiplier);
}

double alphaSlideSecond(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    const auto* m = motionOf(state, marker);
    const double now = state.playheadSeconds;
    const double start = marker.slideTraceSecond;
    if (!m || !m->slide || now <= start || now >= marker.endSecond) return now;
    const auto& curve = *m->slide;
    const double duration = marker.endSecond - start;
    const double first = curve.integral(start);
    const double total = curve.integral(marker.endSecond) - first;
    const double elapsed = curve.integral(now) - first;
    return start + duration * std::clamp(elapsed / (total > epsilon ? total : duration), 0., 1.);
}

AlphaVisual alphaVisual(const PreviewFrameState& state, const TimelineNoteMarker& marker, Target component)
{
    AlphaVisual result;
    const auto* motion = motionOf(state, marker);
    if (!motion) return result;
    const auto& tracks = state.alphaScene->tracks;
    const auto note = noteKey(marker, component);
    const bool track = component == Target::Slide || component == Target::SlideStar;
    const double appearance = track ? marker.second - motion->track.appearLeadInSeconds : motion->appearance;
    const double now = state.playheadSeconds;
    const auto sample = [&](Kind base, Kind live, Value fallback) {
        const Event* e = resolve(tracks, note, live, now, false);
        if (!e) e = resolve(tracks, note, base, marker.second, false);
        if (!e) e = resolve(tracks, note, live, now, true);
        if (!e) e = resolve(tracks, note, base, marker.second, true);
        if (!e) return fallback;
        const auto& c = e->curve;
        const double t = progress(c, now - (e->kind == live ? e->second : appearance));
        return Value{std::lerp(c.from.x, c.to.x, t), std::lerp(c.from.y, c.to.y, t),
                     std::lerp(c.from.z, c.to.z, t)};
    };
    const auto size = sample(Kind::Size, Kind::SizeV, {1, 1, 1});
    result.sizeX = size.x;
    result.sizeY = size.y;
    result.opacity = std::clamp(sample(Kind::Alpha, Kind::AlphaV, {1}).x, 0., 1.);
    result.angle = sample(Kind::Angle, Kind::AngleV, {}).x;
    const auto color = sample(Kind::Color, Kind::ColorV, {-1, -1, -1});
    if (color.x != -1 || color.y != -1 || color.z != -1) {
        const auto channel = [](double c) { return qRound(std::clamp(c, 0., 255.)); };
        result.color = QColor(channel(color.x), channel(color.y), channel(color.z));
    }
    return result;
}

void applyAlphaVisual(PreviewSpriteDescriptor& sprite, const AlphaVisual& visual)
{
    sprite.width *= visual.sizeX;
    sprite.height *= visual.sizeY;
    sprite.opacity *= visual.opacity;
    sprite.rotationDegrees -= visual.angle;
    sprite.tint = visual.color;
}

}  // namespace miacode::preview::scene
