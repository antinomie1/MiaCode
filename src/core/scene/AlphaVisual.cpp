#include "core/scene/AlphaVisual.h"

#include "core/chart/alpha/AlphaMedia.h"

#include "core/scene/PreviewFrameState.h"
#include "core/scene/PreviewSpriteDescriptor.h"
#include "core/scene/PreviewTrackShared.h"

#include <QImageReader>
#include <QHash>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <limits>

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

    // Nodes split at zero speed, so the integral is monotone on each
    // interval. Find either edge of a Touch warning even when SV reverses.
    double lastTime(double judge, double threshold) const
    {
        double end = judge;
        auto it = std::upper_bound(points.cbegin(), points.cend(), judge,
            [](double t, const Knot& p) { return t < p.time; });
        while (it != points.cbegin()) {
            const auto& point = *--it;
            const auto value = integral(end);
            if (std::abs(value - threshold) <= epsilon) return end;
            if (threshold >= std::min(point.area, value) && threshold <= std::max(point.area, value)) {
                double lo = point.time, hi = end;
                for (int step = 0; step < 36; ++step) {
                    const double mid = (lo + hi) * .5;
                    if ((integral(mid) < threshold) == (value > point.area)) lo = mid;
                    else hi = mid;
                }
                return (lo + hi) * .5;
            }
            end = point.time;
        }
        const auto& first = points.constFirst();
        if (std::abs(first.speed) > epsilon) {
            const auto time = first.time + (threshold - first.area) / first.speed;
            if (time <= end + epsilon) return std::min(time, end);
        }
        return -std::numeric_limits<double>::infinity();
    }

    double appearance(double judge, double distance, double speed, bool touch) const
    {
        if (std::abs(speed) < epsilon) return judge;
        const auto atJudge = integral(judge);
        const auto before = lastTime(judge, atJudge - distance / speed);
        const auto latest = touch ? std::max(before, lastTime(judge, atJudge + distance / speed)) : before;
        return std::isfinite(latest) ? latest : judge;
    }

    // First crossing drives activation and SPAWNMODE Once. Birth gradients
    // use the last approach instead, as in SvController.GetRingAppearanceTime.
    double firstCrossing(double judge, double distance, double speed, double start = -2.) const
    {
        start = std::min(start, judge);
        if (std::abs(speed) < epsilon) return start;
        const double threshold = integral(judge) - distance / speed;
        const auto reached = [&](double time) { return (integral(time) - threshold) * speed >= -epsilon; };
        if (reached(start)) return start;
        const auto next = std::upper_bound(points.cbegin(), points.cend(), start,
            [](double t, const Knot& p) { return t < p.time; });
        for (auto i = next - points.cbegin(); i <= points.size(); ++i) {
            const double end = i < points.size() ? std::min(judge, points[i].time) : judge;
            if (end <= start) continue;
            if (reached(end)) {
                double lo = start, hi = end;
                for (int n = 0; n < 36; ++n) {
                    const double mid = (lo + hi) * .5;
                    if (reached(mid)) hi = mid;
                    else lo = mid;
                }
                return hi;
            }
            if (end >= judge) break;
            start = end;
        }
        return judge;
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

// Connected SlideDrop objects divide their total travel time by the
// distance from each head through its last arrow, excluding the final
// judgement point. This affects the animation, never the authored timing.
QVector<double> connectedStarts(const TimelineNoteMarker& marker)
{
    const auto count = marker.slideSegmentShootSeconds.size();
    if (count < 2 || marker.borrowedPath || marker.touchSlide
        || count != marker.slideSegmentDurations.size() || count != marker.slideSegmentPoints.size()
        || count != marker.slideTrackAreaPoints.size()) return {};

    QVector<double> starts;
    starts.reserve(count);
    double length = 0;
    for (qsizetype i = 0; i < count; ++i) {
        const auto& path = marker.slideSegmentPoints.at(i);
        if (path.isEmpty()) return {};
        starts.append(length);
        QPointF previous = path.constFirst();
        const auto distance = [&](QPointF p) { return std::hypot(p.x() - previous.x(), p.y() - previous.y()); };
        for (const auto& area : marker.slideTrackAreaPoints.at(i)) {
            if (area.isEmpty()) continue;
            // The built-in reference and generated paths store arrows in
            // opposite draw orders. Walk each area from the nearer end.
            const bool reverse = distance(area.constLast()) < distance(area.constFirst());
            for (qsizetype j = 0; j < area.size(); ++j) {
                const auto point = area.at(reverse ? area.size() - j - 1 : j);
                length += distance(point);
                previous = point;
            }
        }
        if (length - starts.constLast() < epsilon) return {};
    }
    const double duration = marker.endSecond - marker.slideTraceSecond;
    for (double& offset : starts) offset = marker.slideTraceSecond + duration * offset / length;
    return starts;
}

bool standardSlide(const TimelineNoteMarker& marker)
{
    return !marker.borrowedPath && !marker.touchSlide && !marker.dZone
        && marker.slideJudgeSequences.isEmpty() && !marker.slideDisplayKey.contains(u'd');
}

bool usesSlideScroll(const Tracks& tracks, const TimelineNoteMarker& marker)
{
    const auto events = tracks.constFind(key(marker.stream, Kind::Sv, Target::Slide));
    if (events == tracks.cend()) return false;
    if (!standardSlide(marker)) return true;
    const auto& changes = events.value();
    auto it = std::upper_bound(changes.cbegin(), changes.cend(), marker.slideTraceSecond + epsilon,
        [](double t, const Event* e) { return t < e->second; });
    if (it != changes.cbegin() && !(*std::prev(it))->reset) return true;
    for (; it != changes.cend() && (*it)->second < marker.endSecond - epsilon; ++it)
        if (!(*it)->reset) return true;
    return false;
}

// JsonDataLoader.SLIDE_AREA_STEP_MAP, indexed by SlideShapeResolver's
// relative endpoint. Each nonzero entry is the cumulative number of
// arrows erased when the moving star crosses the next area boundary.
using Cuts = std::array<quint8, 12>;
Cuts slideCuts(QStringView key)
{
    if (key.size() < 3 || key.size() > 4) return {};
    const int start = key.front().digitValue();
    const int end = key.back().digitValue();
    if (start < 1 || start > 8 || end < 1 || end > 8) return {};
    const int span = (end - start + 8) % 8;
    const int mirror = (8 - span) % 8;
    const auto shape = key.at(1);
    if (shape == u'-') {
        if (span == 2 || span == 6) return {2,8,13};
        if (span == 3 || span == 5) return {3,8,12,18};
    }
    if (shape == u'-' || shape == u'v') return {3,6,11,15,19};
    if (shape == u's' || shape == u'z') return {3,8,11,17,21,24,30};
    if (shape == u'V' && key.size() == 4) {
        static constexpr Cuts turns[] = {{}, {2,7,15,21,26,32}, {2,8,17,20,26,29,34},
                                         {2,8,17,22,26,32}, {2,8,16,22,28}};
        const auto leg = (key.at(2).digitValue() - start + 8) % 8;
        return turns[std::min(4, leg == 6 ? span : mirror)];
    }
    if (shape == u'<' || shape == u'>' || shape == u'^') {
        static constexpr Cuts arcs[] = {{3,11,19,27,35,43,50,58,63}, {3,7}, {3,11,15}, {3,11,19,23},
            {3,11,19,27,31}, {3,11,19,27,35,39}, {3,11,19,27,35,43,47}, {3,11,19,27,35,43,50,55}};
        const bool upper = start <= 2 || start >= 7;
        if (shape == u'^') return arcs[std::min(span, mirror)];
        return arcs[(shape == u'>') == upper ? span : mirror];
    }
    if (shape != u'p' && shape != u'q') return {};
    static constexpr Cuts singles[] = {
        {3,8,11,14,17,21,24,27,33}, {3,8,11,14,18,21,24,30}, {3,9,12,16,19,23,27},
        {3,9,13,16,20,24}, {3,9,13,17,21}, {3,8,11,15,18,21,25,28,31,35,38,42},
        {3,8,12,15,18,22,25,28,32,35,39}, {3,8,11,14,17,21,24,27,30,36}};
    static constexpr Cuts doubles[] = {
        {3,7,13,17,26,32,35}, {3,7,12,16,25,28}, {3,6,12,15,22}, {3,7,12,16,25,29,35,40,44,49},
        {3,7,12,16,25,29,35,40,44,49}, {3,7,12,16,25,28,34,38,41,48},
        {3,7,13,17,27,31,37,41,46}, {3,7,12,16,25,29,35,41}};
    const int i = shape == u'p' ? span : mirror;
    return key.size() == 3 ? singles[i] : doubles[i];
}

struct Motion {
    std::shared_ptr<const Scroll> scroll;
    std::shared_ptr<const Scroll> slide;
    std::shared_ptr<const Scroll> slideFade;
    QVector<double> segmentStarts;
    double hs = 1, spawn = 1.225, destroy = 4.8, bounce = 0, direction = 1;
    bool once = false;
    double bounceHs = 1;
    double visible = 0, appearance = 0, crossed = 0, tailCrossed = 0;
    double touchDuration = 0;
    double touchJustSecond = std::numeric_limits<double>::infinity();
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
    bool animatedSize = false, animatedColor = false, animatedAlpha = false;
};

namespace {

std::shared_ptr<const Scroll> birthCurve(const Scroll& source, const TimelineNoteMarker& note,
                                         const Curve& hs, double distance, double& appearance)
{
    // Solve for the birth time before baking the product of the global
    // scroll curve and the per-note HS transition (SvController).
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
    double lo = judge - std::max(.01, judge - appearance);
    for (int i = 0; i < 24 && !reached(lo); ++i) lo = judge - 2 * (judge - lo);
    if (reached(lo)) {
        double hi = judge;
        for (int i = 0; i < 28; ++i) {
            const double mid = (hi + lo) / 2;
            if (reached(mid)) lo = mid;
            else hi = mid;
        }
        appearance = (hi + lo) / 2;
    }
    const double start = appearance;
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
    return product;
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
        if (!event.curve.easing.isEmpty()) {
            animatedSize |= event.kind == Kind::Size || event.kind == Kind::SizeV;
            animatedColor |= event.kind == Kind::Color || event.kind == Kind::ColorV;
            animatedAlpha |= event.kind == Kind::Alpha || event.kind == Kind::AlphaV;
        }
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
            // Enter the absolute-distance warning band from either side.
            const auto initial = motion.scroll->integral(std::min(judge, -2.));
            const auto farEdge = motion.scroll->integral(judge) + motion.touchDuration;
            motion.visible = motion.scroll->firstCrossing(judge, motion.touchDuration, initial > farEdge ? -1 : 1);
            motion.appearance = motion.scroll->appearance(judge, motion.touchDuration, speed <= epsilon ? 0 : 1, true);
        } else {
            motion.spawn = attr(Kind::Spawn, 1.225);
            motion.destroy = attr(Kind::Destroy, 4.8);
            motion.once = attr(Kind::SpawnMode, 0) != 0;
            motion.bounce = attr(Kind::Bounce, 0);
            motion.visible = motion.scroll->firstCrossing(judge, physicalDistance(), motion.hs);
            motion.appearance = motion.scroll->appearance(judge, physicalDistance(), motion.hs, false);
        }
        // The bounce uses the authored HS and the last non-zero SV at
        // judgement. The per-note HS animation is baked into its progress.
        double takeoff = judge;
        if (motion.bounce > 0 && std::abs(motion.hs) > epsilon) {
            motion.bounceHs = motion.hs;
            motion.direction = motion.scroll->direction(judge) * std::copysign(1., motion.hs);
            takeoff = motion.scroll->firstCrossing(judge, motion.bounce, motion.hs * motion.direction, 0.);
        }
        if (const auto* hs = find(Kind::Hs, note); hs && !hs->curve.easing.isEmpty()) {
            motion.scroll = birthCurve(*motion.scroll, marker, hs->curve, physicalDistance(), motion.appearance);
            motion.hs = 1;
            motion.visible = motion.appearance;
            if (touch) motion.touchDuration = physicalDistance();
        }
        if (note.type == Target::Touch && marker.alphaTouchLayout && !marker.borrowedPath) {
            // TouchDrop latches its JUST frame on the first approach within
            // 20 ms of scroll, even if an SV reversal opens the petals again.
            // Bake that crossing once so seeking needs no prior frames.
            const double initial = motion.scroll->integral(motion.visible) - motion.scroll->integral(judge);
            // Match the strict < .02 test despite firstCrossing's inclusive tolerance.
            constexpr double justWindow = .02 - 2 * epsilon;
            motion.touchJustSecond = std::abs(motion.hs) <= epsilon ? motion.visible
                : motion.scroll->firstCrossing(judge, justWindow, initial > 0 ? -1 : 1, motion.visible);
        }
        if (motion.once) {
            const double length = std::abs(motion.destroy - motion.spawn);
            motion.crossed = motion.scroll->firstCrossing(judge, length, ringSpeed * motion.hs);
            motion.tailCrossed = motion.scroll->firstCrossing(marker.endSecond, length, ringSpeed * motion.hs);
        }
        if (motion.bounce > 0) motion.visible = takeoff;
        if (marker.borrowedPath) motion.visible = motion.appearance = marker.second;
        if (marker.borrowedPath || marker.type == u"slide" || marker.type == u"wifi") {
            // HS only changes the trail's reveal. Its birth curve ignores
            // SV, which separately drives the moving star after the wait.
            const auto* hs = lookup(tracks, note.stream, Kind::Hs, Target::Slide, judge);
            const double speed = ringSpeed * std::abs(hs ? hs->curve.from.x : 1.);
            const double distance = marker.headlessImmediate ? 0. : marker.type == u"wifi" ? 3. : 3.926913;
            double lead = speed <= .0001 ? 0 : distance / speed;
            const auto* animated = find(Kind::Hs, noteKey(marker, Target::Slide));
            if (distance > 0 && animated && !animated->curve.easing.isEmpty()) {
                static const Scroll steady{{{0., 1., 0., 0.}}};
                double appearance = judge - lead;
                motion.slideFade = birthCurve(steady, marker, animated->curve, distance / ringSpeed, appearance);
                lead = judge - appearance;
            }
            motion.track = {lead, marker.touchSlide && !motion.slideFade ? std::max(0., lead - .2) : 0.};
            if (usesSlideScroll(tracks, marker)) {
                motion.slide = curveFor(Target::Slide);
                motion.segmentStarts = connectedStarts(marker);
            }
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

std::optional<int> alphaHiddenArrows(const PreviewFrameState& state, const TimelineNoteMarker& marker,
                                     double slideSecond)
{
    const auto* motion = motionOf(state, marker);
    if (!motion || !motion->slide || state.muriRenderOptions.renderMode != RenderMode::Native
        || marker.fakeTrack || !standardSlide(marker)) return {};
    if (slideSecond <= marker.slideTraceSecond) return 0;
    if (marker.type == u"wifi") {
        // WifiDrop.HideBar uses inclusive indices, unlike SlideDrop.
        static constexpr int rows[] = {1, 2, 5, 7, 11};
        const double duration = std::max(epsilon, marker.endSecond - marker.slideTraceSecond);
        const double fraction = std::clamp((slideSecond - marker.slideTraceSecond) / duration, 0., 1.);
        return rows[int(fraction * 4)];
    }
    int segment = 0;
    qreal progress = 0;
    previewSlideStarSegment(marker, slideSecond, int(marker.slideTrackAreaPoints.size()), &segment, &progress);
    const auto steps = slideCuts(marker.slideSegmentKeys.value(segment));
    const auto count = std::find(steps.begin(), steps.end(), 0) - steps.begin();
    if (!count) return {};
    const auto crossed = int(progress * count);
    int hidden = crossed > 0 ? steps[crossed - 1] : 0;
    for (int i = 0; i < segment; ++i)
        for (const auto& area : marker.slideTrackAreaPoints.at(i)) hidden += int(area.size());
    return hidden;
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

double alphaBounceLead(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    const auto* m = motionOf(state, marker);
    if (!m || m->bounce <= 0 || marker.borrowedPath) return 0;
    if ((marker.type == u"slide" || marker.type == u"wifi") && !marker.hasHeadStar) return 0;
    return std::max(0., marker.second - m->visible);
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
    if (now >= target && ((!marker.fakeHead && !marker.noiseJudgment) || marker.type == u"hold"))
        return {m->destroy * pixelsPerUnit, 1};
    const double delta = m->scroll->integral(now) - m->scroll->integral(target);
    const double sign = m->destroy < m->spawn ? -1. : 1.;
    if (m->bounce > 0 && tail) {
        // While airborne the whole Hold bounces as one body. Retraction
        // starts at the head beat and uses the tail's remaining scroll.
        const auto head = alphaRing(state, marker);
        if (head.scale <= 0) return {};
        const auto remaining = m->scroll->integral(target) - m->scroll->integral(std::max(now, marker.second));
        const double limit = std::abs(m->destroy - m->spawn);
        const auto body = std::clamp(sign * state.alphaScene->ringSpeed * m->hs * remaining, -limit, limit);
        return {head.distance - body * pixelsPerUnit, std::abs(body) > .001 ? 1. : 0.};
    }
    if (m->bounce > 0 && now < target) {
        const double t = 1 + m->direction * m->bounceHs * delta / m->bounce;
        if (now < m->visible || (t < -epsilon && !m->once)) return {};
        const double radius = m->destroy - m->direction * (m->destroy - m->spawn) * 4 * t * (1 - t);
        return {radius * pixelsPerUnit, 1};
    }
    const double radius = m->destroy + sign * state.alphaScene->ringSpeed * m->hs * delta;
    const double distance = (radius - m->spawn) * sign;
    if (distance >= 0 || (m->once && now >= (tail ? m->tailCrossed : m->crossed)))
        return {radius * pixelsPerUnit, 1};
    return {m->spawn * pixelsPerUnit, tail ? 0. : std::clamp(1. + distance / scaleDistance, 0., 1.)};
}

double alphaTouchWarningProgress(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    const auto* m = motionOf(state, marker);
    if (!m || m->touchDuration <= 0) return -1;
    if (std::abs(m->hs) <= epsilon) return 1;
    const double distance = std::abs(m->scroll->integral(state.playheadSeconds) - m->scroll->integral(marker.second));
    return 1 - distance / m->touchDuration;
}

bool alphaTouchJustVisible(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    const auto* motion = motionOf(state, marker);
    if (!marker.alphaTouchLayout || marker.borrowedPath) return false;
    if (motion ? state.playheadSeconds < motion->touchJustSecond
               : state.playheadSeconds <= marker.second - .02) return false;
    const double end = alpha::headDisplayEnd(marker);
    return marker.fakeHead ? state.playheadSeconds <= end : state.playheadSeconds < end;
}

double alphaTouchDelta(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    if (state.playheadSeconds >= marker.second) {
        if (marker.fakeHead && marker.type == u"touch" && state.playheadSeconds <= alpha::headDisplayEnd(marker))
            return -epsilon;
        return state.playheadSeconds - marker.second;
    }
    const double t = alphaTouchWarningProgress(state, marker);
    const auto* m = motionOf(state, marker);
    const auto timing = previewTouchTimingForFlowSpeed(state.render.touchFlowSpeed);
    if (!m || t <= 0) return -timing.durationSeconds;
    // View mirrors both signed approaches until judgment. Only the
    // sustained TouchHold animation keeps the signed scroll afterwards.
    return std::min(-epsilon, (t - 1) * timing.durationSeconds);
}

PreviewSlideTrackTiming alphaTrackTiming(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    if (const auto* m = motionOf(state, marker)) return m->track;
    return previewSlideTrackTimingForEffectiveFlowSpeed(state.render.tapFlowSpeed * marker.hsMultiplier);
}

double alphaTrackOpacity(const PreviewFrameState& state, const TimelineNoteMarker& marker,
                         const PreviewSlideTrackTiming& timing)
{
    const auto* m = motionOf(state, marker);
    const double now = state.playheadSeconds;
    if (!m || !m->slideFade) {
        return sampleSlideTrackPreTraceOpacity(marker.second, now,
            timing.appearLeadInSeconds, timing.fullBrightLeadInSeconds);
    }
    if (now >= marker.second) return 1;
    const auto& curve = *m->slideFade;
    const double appearance = marker.second - timing.appearLeadInSeconds;
    if (now <= appearance) return 0;
    const double origin = curve.integral(appearance);
    const double distance = curve.integral(marker.second) - origin;
    if (std::abs(distance) <= 1e-6) return 0;
    return std::clamp((curve.integral(now) - origin) / distance, 0., 1.);
}

double alphaSlideSecond(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    return alphaSlideSecondAt(state, marker, state.playheadSeconds);
}

QVector<double> alphaSlideTimeBoundaries(const PreviewFrameState& state, const TimelineNoteMarker& marker,
                                         double from, double to)
{
    QVector<double> times;
    const auto* motion = motionOf(state, marker);
    if (!motion || !motion->slide) return times;

    // Scroll knots include stops and reversals. At a join a stationary
    // segment can jump to its endpoint, so sample both sides of the jump.
    const auto& knots = motion->slide->points;
    auto knot = std::upper_bound(knots.cbegin(), knots.cend(), from,
        [](double t, const Knot& p) { return t < p.time; });
    for (; knot != knots.cend() && knot->time < to; ++knot) times.append(knot->time);
    const auto appendJoin = [&](double time) {
        if (time > from && time <= to) {
            times.append(std::nextafter(time, from));
            times.append(time);
        }
    };
    const auto& starts = motion->segmentStarts;
    for (auto it = std::upper_bound(starts.cbegin(), starts.cend(), from);
         it != starts.cend() && *it <= to; ++it) appendJoin(*it);
    appendJoin(marker.endSecond);
    std::sort(times.begin(), times.end());
    times.erase(std::unique(times.begin(), times.end()), times.end());
    return times;
}

double alphaSlideSecondAt(const PreviewFrameState& state, const TimelineNoteMarker& marker, double now)
{
    const auto* m = motionOf(state, marker);
    double start = marker.slideTraceSecond;
    double end = marker.endSecond;
    if (!m || !m->slide || now <= start || now >= end) return now;
    // Each connected SlideDrop normalizes its own SV integral. Touch Slide
    // and inherited paths have one continuous motion over the whole route.
    double mappedStart = start, mappedDuration = end - start;
    const auto& times = m->segmentStarts;
    if (!times.isEmpty()) {
        const auto next = std::upper_bound(times.cbegin(), times.cend(), now);
        const auto i = std::max<qsizetype>(0, next - times.cbegin() - 1);
        start = times.at(i);
        end = times.value(i + 1, end);
        // Reuse the game's existing segment and arrow lookup by returning
        // the same fraction on the marker's original time axis.
        mappedStart = marker.slideSegmentShootSeconds.at(i);
        mappedDuration = marker.slideSegmentDurations.at(i);
    }
    const auto& curve = *m->slide;
    const double duration = end - start;
    if (duration <= 1e-6) return end;
    const double first = curve.integral(start);
    const double total = curve.integral(end) - first;
    const double elapsed = curve.integral(now) - first;
    return mappedStart + mappedDuration * std::clamp(elapsed / (total > 1e-6 ? total : duration), 0., 1.);
}

double alphaTouchHoldElapsed(const PreviewFrameState& state, const TimelineNoteMarker& marker)
{
    const auto* m = motionOf(state, marker);
    if (!m) return state.playheadSeconds - marker.second;
    if (std::abs(m->hs) < epsilon) return 0;
    const auto delta = m->scroll->integral(state.playheadSeconds) - m->scroll->integral(marker.second);
    return m->hs < 0 ? -delta : delta;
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
        // View's LiveNoteVisualController overlays fixed-value V commands.
        // Animated channels instead resolve both typed tracks before globals
        // (NotePropertyAnimation), including the always-animated ANGLE channel.
        const bool animated = base == Kind::Angle ||
            (base == Kind::Color && state.alphaScene->animatedColor) ||
            (base == Kind::Size && state.alphaScene->animatedSize) ||
            (base == Kind::Alpha && state.alphaScene->animatedAlpha);
        if (!e && !animated) e = resolve(tracks, note, live, now, true);
        if (!e) e = resolve(tracks, note, base, marker.second, false);
        if (!e && animated) e = resolve(tracks, note, live, now, true);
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
