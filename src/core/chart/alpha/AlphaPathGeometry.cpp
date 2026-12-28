// Geometry ported from MajdataViewAlpha's TouchSlideDrop, SlideDrop and
// SlideCodePathGeometry (GPL-3.0). No Unity assets are required at runtime.
#include "core/chart/alpha/AlphaPathInternal.h"

#include "common/TaskCancellation.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace miacode::alpha::path {

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kTurn = 2 * kPi;
constexpr double kDegree = kPi / 180;
constexpr double kSector = kPi / 4;
constexpr double kCodeStep = 0.055;

double magnitude(QPointF v)
{
    return std::hypot(v.x(), v.y());
}

double angle(QPointF v)
{
    return std::atan2(v.y(), v.x());
}

QPointF polar(double radius, double radians)
{
    return {radius * std::cos(radians), radius * std::sin(radians)};
}

QPointF rotate(QPointF p, double radians)
{
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    return {c * p.x() - s * p.y(), s * p.x() + c * p.y()};
}

double laneAngle(int lane, bool shifted = false)
{
    return (shifted ? 135 : 112.5) * kDegree - kSector * lane;
}

double sweep(double from, double to, int direction, bool full = false)
{
    double delta = std::fmod((to - from) * direction, kTurn);
    if (delta < 0) delta += kTurn;
    if (delta < 1e-6 || kTurn - delta < 1e-6) delta = full ? kTurn : 0;
    return delta * direction;
}

struct Circle {
    QPointF center;
    double radius;
    QPointF at(double radians) const { return center + polar(radius, radians); }
};

Circle orbit(int index)
{
    if (index == 0) return {{}, kJudgeRadius * std::cos(3 * kPi / 8)};
    if (index == 9) return {{}, kJudgeRadius};
    const double r = kJudgeRadius * std::cos(kPi / 8) / 2;
    return {polar(r, laneAngle(index, true)), r};
}

bool tangentAngle(QPointF point, const Circle& circle, int sign, double& out)
{
    const QPointF v = point - circle.center;
    const double distance = magnitude(v);
    if (distance < circle.radius - 1e-6) return false;
    out = angle(v);
    if (distance > circle.radius + 1e-6)
        out += sign * std::acos(std::clamp(circle.radius / distance, -1.0, 1.0));
    return true;
}

void arc(Path& path, const Circle& circle, double from, double delta, double spacing = kCodeStep)
{
    const int count = std::max(1, int(std::ceil(circle.radius * std::abs(delta) / spacing)));
    for (int i = 1; i <= count; ++i) path.append(circle.at(from + delta * i / count));
}

void appendOrbit(Path& path, const Circle& circle, double from, double to, int direction, bool full = false)
{
    arc(path, circle, from, sweep(from, to, direction, full));
}

// Side ↔ outer transfers use a fixed connector circle, not the common
// tangent used between two inner orbits.
double joinOuter(Path& path, int current, int next, double entry, int direction)
{
    const double b = std::cos(kPi / 8) / 2;
    const double a = 1 - b;
    const double c = std::cos(kSector);
    const double s = (a*a + b*b - 2*a*b*c) / (2*a - 2*b*c);
    const double transfer = std::acos(std::clamp((s*s + b*b - (a-s)*(a-s)) / (2*b*s), -1.0, 1.0));
    const double axis = laneAngle(current == 9 ? next : current, true);
    const int sign = current == 9 ? -direction : direction;
    const double innerAngle = axis - sign * transfer;
    const double outerAngle = axis + sign * kSector;
    const Circle connector{polar(kJudgeRadius * (a - s), outerAngle), kJudgeRadius * (b + s)};
    if (current == 9) {
        appendOrbit(path, orbit(current), entry, outerAngle, direction, true);
        appendOrbit(path, connector, outerAngle, innerAngle, direction);
        return innerAngle;
    }
    appendOrbit(path, orbit(current), entry, innerAngle, direction);
    appendOrbit(path, connector, innerAngle, outerAngle, direction);
    return outerAngle;
}

double joinOrbits(Path& path, int current, int next, double entry, int direction)
{
    const auto first = orbit(current);
    if (current == next) {
        arc(path, first, entry, kTurn * direction);
        return entry;
    }
    if (current == 9 || next == 9) return joinOuter(path, current, next, entry, direction);
    const auto second = orbit(next);
    const auto delta = second.center - first.center;
    const double ratio = (first.radius - second.radius) / magnitude(delta);
    const double tangent = angle(delta) - direction * std::acos(std::clamp(ratio, -1.0, 1.0));
    appendOrbit(path, first, entry, tangent, direction);
    path.append(second.at(tangent));
    return tangent;
}

bool appendCode(Path& path, const Segment& segment, PathResult& result)
{
    int current = -1;
    int direction = 0;
    double entry = 0;
    for (int i = 0; i <= segment.code.size(); ++i) {
        task::CancellationScope::checkpoint();
        const bool end = i == segment.code.size();
        const auto step = end ? Instruction{'K', 0, int(segment.shapeOffset + segment.shape.size())}
                              : segment.code.at(i);
        if (step.orbit()) {
            direction = step.command == 'P' ? 1 : -1;
            if (current < 0) {
                const auto circle = orbit(step.argument);
                if (!tangentAngle(path.points.back(), circle, direction, entry)) {
                    fail(result, Error::Tangent, step.offset);
                    return false;
                }
                path.append(circle.at(entry));
            } else {
                entry = joinOrbits(path, current, step.argument, entry, direction);
            }
            current = step.argument;
            continue;
        }
        QPointF node;
        if (end) node = segment.end.point();
        else if (step.command == 'A') node = polar(kJudgeRadius, laneAngle(step.argument));
        else if (step.command == 'B')
            node = polar(kJudgeRadius * std::cos(3 * kPi / 8) / std::cos(kPi / 8), laneAngle(step.argument));

        path.endsWithLine = true;
        if (current >= 0) {
            const auto circle = orbit(current);
            double exit = 0;
            if (!tangentAngle(node, circle, -direction, exit)) {
                fail(result, Error::Tangent, step.offset);
                return false;
            }
            appendOrbit(path, circle, entry, exit, direction);
            path.endsWithLine = std::abs(magnitude(node - circle.center) - circle.radius) > 1e-6;
            current = -1;
        }
        path.append(node);
    }
    return true;
}

struct TemplateArc {
    Circle circle;
    double sweepDegrees;
};

// SlideDrop fits each authored p / pp turn separately. Store just the
// resulting circle and sweep by relative endpoint; no sampled artwork.
// The sweep distinguishes a short detour from one with an extra lap.
constexpr TemplateArc kCenterArcs[] = {
    {{{}, 1.838071}, 234.899}, {{{}, 1.835047}, 176.608},
    {{{}, 1.839500}, 117.343}, {{{}, 1.833354},  88.723},
    {{{}, 1.840490},  44.323}, {{{}, 1.835815}, 367.726},
    {{{}, 1.838364}, 308.570}, {{{}, 1.841620}, 278.842}
};
constexpr TemplateArc kSideArcs[] = {
    {{{2.198681, -0.037657}, 2.232679}, 217.610}, {{{2.195864, -0.036920}, 2.235783}, 193.597},
    {{{2.172137, -0.046464}, 2.212219}, 109.608}, {{{2.207704, -0.046003}, 2.229669}, 399.017},
    {{{2.196000, -0.037147}, 2.237107}, 350.515}, {{{2.194730, -0.031351}, 2.231205}, 326.508},
    {{{2.191934, -0.024720}, 2.233136}, 289.912}, {{{2.189307, -0.037509}, 2.227629}, 266.743}
};

void detour(Path& path, const Segment& segment)
{
    const QPointF start = segment.start.point();
    const QPointF end = segment.end.point();
    const bool mirrored = segment.shape.back() == u'q' || segment.shape == u"Q";
    const bool reverse = segment.shape.startsWith(u'r');
    const int direction = mirrored != reverse ? -1 : 1;
    int a = reverse ? segment.end.lane : segment.start.lane;
    int b = reverse ? segment.start.lane : segment.end.lane;

    Circle circle;
    double originalSweep = 0;
    if (segment.orbit == 0 || segment.orbit == 9) {
        circle = orbit(segment.orbit);
    } else {
        if (segment.orbit > 0) {
            a = mirrored ? segment.orbit % 8 + 1 : (segment.orbit + 5) % 8 + 1;
            b = (a + 3) % 8 + 1;
        }
        const int relative = ((mirrored ? a - b : b - a) + 8) % 8;
        const bool center = segment.shape == u"p" || segment.shape == u"q";
        const auto& shape = center ? kCenterArcs[relative] : kSideArcs[relative];
        circle = shape.circle;
        originalSweep = shape.sweepDegrees * kDegree;
        if (mirrored) circle.center.rx() *= -1;
        circle.center = rotate(circle.center, -kSector * (mirrored ? a : a - 1));
    }

    double entry = 0;
    double exit = 0;
    if (!tangentAngle(start, circle, direction, entry) || !tangentAngle(end, circle, -direction, exit)) {
        // An inherited orbit can enclose a touch endpoint. View then uses
        // the chord. SlideCode instead diagnoses this in appendCode().
        path.append(end);
        return;
    }
    double delta = sweep(entry, exit, direction);
    while (std::abs(delta) + kPi < originalSweep) delta += direction * kTurn;
    path.append(circle.at(entry));
    arc(path, circle, entry, delta, originalSweep ? 0.08 : kCodeStep);
    path.append(end);
}

void spiral(Path& path, const Segment& segment)
{
    const QPointF from = segment.start.point();
    const QPointF to = segment.end.point();
    const auto shape = segment.shape.front();
    const int loops = int(segment.shape.size());
    if (loops == 1 && (segment.start.area == 'C' || segment.end.area == 'C')) {
        const QPointF chord = to - from;
        const auto control = (to + from) * 0.5 + QPointF(-chord.y(), chord.x()) * (shape == u'<' ? -0.35 : 0.35);
        for (int i = 1; i <= 256; ++i) {
            const double t = i / 256.0;
            path.append((1-t)*(1-t)*from + 2*t*(1-t)*control + t*t*to);
        }
        return;
    }
    const double start = angle(from);
    const int lane = segment.start.lane;
    const bool lower = lane >= 3 && lane <= 6;
    const int direction = (shape == u'>') == lower ? 1 : -1;
    double delta = sweep(start, angle(to), direction, true);
    if (shape == u'^') {
        delta = sweep(start, angle(to), 1);
        if (delta > kPi + 1e-8) delta -= kTurn;
    }
    delta += (loops - 1) * direction * kTurn;
    const double r0 = magnitude(from);
    const double r1 = magnitude(to);
    for (int lap = 0; lap < loops; ++lap) {
        task::CancellationScope::checkpoint();
        for (int i = 1; i <= 256; ++i) {
            const double t = (lap + i / 256.0) / loops;
            path.append(polar(r0 + (r1 - r0) * t, start + delta * t));
        }
    }
}

void lightning(Path& path, const Segment& segment)
{
    const bool mirror = segment.shape == u"z";
    const int lane = segment.start.lane;
    // Preserve the two sharp corners when either endpoint moves onto D.
    for (auto corner : {QPointF(-1.642, 0.955), QPointF(1.66, -0.933)}) {
        if (mirror) corner.rx() *= -1;
        path.append(rotate(corner, -kSector * (mirror ? lane : lane - 1)));
    }
    path.append(segment.end.point());
}

}  // namespace

QPointF Position::point() const
{
    double radius = kJudgeRadius;
    switch (area) {
    case 'C': return {};
    case 'A': case 'D': radius = 4.1; break;
    case 'B': radius = 2.3; break;
    case 'E': radius = 3.0; break;
    }
    return polar(radius, laneAngle(lane, shifted()));
}

QString Position::text() const
{
    if (area == 'C') return QStringLiteral("C");
    const QString number = QString::number(lane);
    if (touch()) return QLatin1Char(area) + number;
    return dZone ? number + u'd' : number;
}

void Path::append(QPointF point)
{
    if (!points.isEmpty()) {
        const double distance = magnitude(point - points.back());
        if (distance < 1e-7) return;
        length += distance;
    }
    points.append(point);
    distances.append(length);
}

QPointF Path::sample(double fraction, double* tangentDegrees) const
{
    const double distance = std::clamp(fraction, 0.0, 1.0) * length;
    const auto it = std::lower_bound(distances.cbegin() + 1, distances.cend(), distance);
    const int high = qMin(int(points.size()) - 1, int(it - distances.cbegin()));
    const auto delta = points.at(high) - points.at(high - 1);
    if (tangentDegrees) *tangentDegrees = angle(delta) / kDegree;
    const double t = (distance - distances.at(high - 1)) / (distances.at(high) - distances.at(high - 1));
    return points.at(high - 1) + delta * t;
}

bool appendGeometry(Path& path, const Segment& segment, PathResult& result)
{
    const auto shape = segment.shape;
    const auto end = segment.end.point();
    const double before = path.length;
    if (path.points.isEmpty()) path.append(segment.start.point());
    path.endsWithLine = shape == u"-" || shape == u"v" || shape == u"V" || shape == u"s" || shape == u"z";
    if (segment.isCode()) {
        if (!appendCode(path, segment, result)) return false;
    } else if (shape == u"-") {
        path.append(end);
    } else if (shape == u"v" || shape == u"V") {
        path.append(shape == u"v" ? QPointF() : segment.middle.point());
        path.append(end);
    } else if (shape == u"s" || shape == u"z") {
        lightning(path, segment);
    } else if (shape.front() == u'<' || shape.front() == u'>' || shape == u"^") {
        spiral(path, segment);
    } else {
        detour(path, segment);
    }
    if (path.length - before < 1e-6 && !segment.isCode()) {
        fail(result, Error::Empty, segment.shapeOffset, int(shape.size()));
        return false;
    }
    return true;
}

void adjustWifi(TimelineNoteMarker& marker, const Segment& segment)
{
    // As in WifiDrop the fan follows the head; its three star endpoints
    // follow the independently authored end key.
    const double turn = segment.start.dZone ? kPi / 8 : 0;
    const double endTurn = segment.end.dZone ? kPi / 8 : 0;
    for (auto& lane : marker.wifiLanePoints) {
        if (lane.size() < 2) continue;
        const auto start = rotate(lane.first(), -turn);
        const auto end = rotate(lane.last(), -endTurn);
        for (int i = 0; i < lane.size(); ++i)
            lane[i] = start + (end - start) * (double(i) / (lane.size() - 1));
    }
    if (segment.start.dZone) {
        for (auto& area : marker.wifiTrackAreaPoints)
            for (auto& point : area) point = rotate(point, -turn);
        for (auto& area : marker.wifiTrackAreaRotations)
            for (auto& rotation : area) rotation += 22.5;
        for (auto& lane : marker.wifiLaneAngles)
            for (auto& rotation : lane) rotation += 22.5;
    }
    marker.slideNativeTrackLength = marker.slideRuntimeTrackLength = 20;
}

}  // namespace miacode::alpha::path
