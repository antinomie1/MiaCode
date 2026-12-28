// Sensor thresholds and area transitions ported from MajdataViewAlpha's
// SlideCodeJudgment and TouchSlideSensorRoute (GPL-3.0), based on
// TeamMajdata/MajdataPlay SlideDataBuilder c3423a4bba536e53921e8fdedab2b9d91121b393.
#include "core/chart/alpha/AlphaPathInternal.h"

#include "common/TaskCancellation.h"
#include "core/chart/alpha/AlphaSensors.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace miacode::alpha::path {

int Position::sensor() const
{
    switch (area) {
    case 'B': return 7 + lane;
    case 'C': return 16;
    case 'D': return 16 + lane;
    case 'E': return 24 + lane;
    default: return dZone ? 16 + lane : lane - 1;
    }
}

namespace {

constexpr double kSensorStep = 0.1;
constexpr int kCenter = 16;

QString padName(int sensor)
{
    if (sensor == kCenter) return QStringLiteral("C");
    const char ring = sensor < 8 ? 'A' : sensor < 16 ? 'B' : sensor < 25 ? 'D' : 'E';
    return QLatin1Char(ring) + QString::number((sensor < 16 ? sensor : sensor - 17) % 8 + 1);
}

const std::array<QPointF, 33>& touchCenters()
{
    static const auto values = [] {
        std::array<QPointF, 33> centers{};
        for (const auto ring : {'A', 'B', 'D', 'E'}) {
            for (int lane = 1; lane <= 8; ++lane) {
                const Position pos{ring, lane};
                centers[pos.sensor()] = pos.point();
            }
        }
        return centers;
    }();
    return values;
}

double squared(QPointF v)
{
    return QPointF::dotProduct(v, v);
}

// A/B/C are sampled with MajdataPlay's narrower code-hit circles, not
// the nearest-touch rule used on the lead-in and lead-out.
int codeSensor(QPointF p)
{
    if (squared(p) < 0.55 * 0.55) return kCenter;
    static const auto centers = [] {
        std::array<QPointF, 16> result;
        for (int i = 0; i < 8; ++i) {
            const auto radial = Position{'K', i + 1}.point() / kJudgeRadius;
            result[i] = radial * 4.4;
            result[i + 8] = radial * 2.1;
        }
        return result;
    }();
    for (int i = 0; i < 8; ++i) {
        if (squared(p - centers[i]) < 0.8 * 0.8) return i;
        if (squared(p - centers[i + 8]) < 0.45 * 0.45) return i + 8;
    }
    return -1;
}

enum class SensorSet { All, Mixed, Key, Shifted };

int nearestSensor(QPointF p, SensorSet allowed)
{
    const auto& centers = allowed == SensorSet::All ? touchCenters() : alpha::sensorCenters();
    const int first = allowed == SensorSet::Shifted ? 16 : 0;
    const int last = allowed == SensorSet::Key ? 16 : 32;
    int nearest = first;
    double best = squared(p - centers[first]);
    for (int i = first + 1; i <= last; ++i) {
        const double distance = squared(p - centers[i]);
        if (distance < best) {
            nearest = i;
            best = distance;
        }
    }
    return nearest;
}

void addArea(QVector<Area>& areas, Area area)
{
    if (!areas.isEmpty() && areas.back().sensor == area.sensor && areas.back().alternate == area.alternate)
        areas.back() = area;
    else
        areas.append(area);
}

// The first area's pad is already known. Each pair supplies its push and
// release distances plus any intervening either/or pads.
bool transition(int a, int b, double from, double to, QVector<Area>& areas)
{
    if (a == b) return true;
    const auto at = [from, to](double f) { return from + f * (to - from); };
    const auto leave = [&](double push, double finish) {
        areas.back().push = at(push);
        areas.back().finish = at(finish);
    };
    const auto pair = [&](double push, double finish, int pad, int alternate) {
        areas.append({pad, alternate, at(push), at(finish)});
    };
    if (a == kCenter && b >= 8) {
        leave(0.40, 0.70);
    } else if (b == kCenter && a >= 8) {
        leave(0.30, 0.60);
    } else if (a == kCenter || b == kCenter) {
        return false;
    } else {
        const bool outward = a >= 8 && b < 8;
        const int i = (outward ? b : a) & 7;
        const int j = (outward ? a : b) & 7;
        const int diff = (j - i) & 7;
        const int gap = std::min(diff, 8 - diff);
        const int step = diff < 4 ? 1 : -1;
        const int mid1 = (i + step) & 7;
        const int mid2 = (i + 2 * step) & 7;
        if (a < 8 && b < 8) {
            if (gap == 1) leave(0.32, 0.68);
            else if (gap == 2) {
                leave(0.20, 0.38);
                pair(0.62, 0.80, mid1, mid1 | 8);
            } else return false;
        } else if (a >= 8 && b >= 8) {
            if (gap == 1) leave(0.35, 0.65);
            else if (gap == 2) {
                leave(0.22, 0.40);
                pair(0.60, 0.78, mid1 | 8, kCenter);
            } else if (gap == 3) {
                leave(0.15, 0.28);
                pair(0.43, 0.57, mid1 | 8, kCenter);
                pair(0.72, 0.85, mid2 | 8, kCenter);
            } else return false;
        } else if (gap == 0) {
            if (outward) leave(0.20, 0.50);
            else leave(0.50, 0.80);
        } else if (gap == 1) {
            if (outward) leave(0.23, 0.55);
            else leave(0.45, 0.77);
        } else if (gap == 3 && outward) {
            leave(0.10, 0.20);
            pair(0.33, 0.46, mid2 | 8, kCenter);
            pair(0.66, 0.80, i | 8, mid1 | 8);
        } else if (gap == 3) {
            leave(0.20, 0.34);
            pair(0.54, 0.67, i | 8, mid1 | 8);
            pair(0.80, 0.90, mid2 | 8, kCenter);
        } else return false;
    }
    addArea(areas, {b, -1, to, to});
    return true;
}

bool codeInterior(const Path& path, double from, double to, bool allowSingle, QVector<Area>& areas)
{
    struct Node {
        int sensor;
        double distance;
    };
    QVector<Node> nodes;
    const int count = std::max(1, int(std::nearbyint((to - from) / kSensorStep)));
    int last = -1;
    double enter = from;
    for (int i = 0; i < count; ++i) {
        const double distance = from + (to - from) * i / count;
        const int current = codeSensor(path.sample(distance / path.length));
        if (current == last) continue;
        if (last >= 0) nodes.append({last, (distance + enter) * 0.5});
        last = current;
        enter = distance;
    }
    const int end = codeSensor(path.sample(to / path.length));
    if (end < 0) return false;
    if (nodes.isEmpty()) {
        if (!allowSingle) return false;
        addArea(areas, {end, -1, to, to});
        return true;
    }
    nodes.front().distance = from;
    nodes.append({end, to});
    QVector<Area> inner{{nodes.front().sensor, -1, from, from}};
    for (int i = 1; i < nodes.size(); ++i) {
        const auto& a = nodes.at(i - 1);
        const auto& b = nodes.at(i);
        if (!transition(a.sensor, b.sensor, a.distance, b.distance, inner)) return false;
    }
    if (inner.size() == 1) {
        if (!allowSingle) return false;
        inner.front().push = inner.front().finish = to;
    } else if (to == path.length) {
        const double tail = path.endsWithLine ? (nodes.at(nodes.size() - 2).sensor < 8 ? 1.30 : 1.59) : 1.75;
        inner[inner.size() - 2].finish = to - tail;
        inner.back().push = inner.back().finish = to;
    }
    for (const auto& area : std::as_const(inner)) addArea(areas, area);
    return true;
}

void endCap(const Path& path, double from, double to, int start, int end, QVector<Area>& areas)
{
    const int count = std::max(1, int(std::ceil((to - from) / kSensorStep)));
    int sensor = start;
    for (int i = 1; i <= count; ++i) {
        const double distance = from + (to - from) * i / count;
        const int next = i == count ? end : nearestSensor(path.sample(distance / path.length), SensorSet::All);
        if (sensor == next) continue;
        addArea(areas, {sensor, -1, distance, distance});
        sensor = next;
    }
    addArea(areas, {sensor, -1, to, to});
}

bool codeAreas(const Path& path, const Position& start, const Position& end, QVector<Area>& areas)
{
    if (!start.touch() && !end.touch() && !start.dZone && !end.dZone)
        return codeInterior(path, 0, path.length, false, areas);

    int first = -1;
    int last = -1;
    const int steps = std::max(1, int(std::ceil(path.length / kSensorStep)));
    for (int i = 0; i <= steps; ++i) {
        if (codeSensor(path.sample(double(i) / steps)) < 0) continue;
        if (first < 0) first = i;
        last = i;
    }
    if (first == 0 && last == steps) return codeInterior(path, 0, path.length, true, areas);
    if (first < 0) {
        endCap(path, 0, path.length, start.sensor(), end.sensor(), areas);
    } else {
        const double from = path.length * first / steps;
        const double to = last == steps ? path.length : path.length * last / steps;
        const int firstSensor = codeSensor(path.sample(double(first) / steps));
        const int lastSensor = codeSensor(path.sample(double(last) / steps));
        if (first > 0) endCap(path, 0, from, start.sensor(), firstSensor, areas);
        if (to > from) {
            if (!codeInterior(path, from, to, true, areas)) return false;
        } else {
            addArea(areas, {firstSensor, -1, from, from});
        }
        if (last < steps) endCap(path, to, path.length, lastSensor, end.sensor(), areas);
    }
    return areas.size() >= 2;
}

void sampledAreas(const Path& path, const Segment& first, const Segment& last,
                  bool touchGeometry, QVector<Area>& areas)
{
    const bool shifted = first.start.dZone;
    const bool mixed = first.start.dZone != last.end.dZone
        || (first.shape == u"V" && first.middle.dZone != shifted)
        || (last.shape == u"V" && last.middle.dZone != shifted);
    const SensorSet sensors = touchGeometry ? SensorSet::All : mixed ? SensorSet::Mixed
        : shifted ? SensorSet::Shifted : SensorSet::Key;
    int sensor = first.start.sensor();
    const double spacing = touchGeometry ? kBarSpacing : path.length / std::max(2.0, std::nearbyint(path.length / 0.47112));
    for (int i = 1; i * spacing <= path.length + 0.0001; ++i) {
        const double distance = std::min(path.length, i * spacing);
        const int next = nearestSensor(path.sample(distance / path.length), sensors);
        if (next == sensor) continue;
        // If the first marker is already in the next zone, View inserts
        // the authored starting sensor before that zero-time transition.
        const double boundary = i == 1 ? 0.0 : distance;
        addArea(areas, {sensor, -1, boundary, boundary});
        sensor = next;
    }
    addArea(areas, {sensor, -1, path.length, path.length});
    if (sensor != last.end.sensor()) addArea(areas, {last.end.sensor(), -1, path.length, path.length});
}

QPointF logicalPoint(QPointF value)
{
    return {value.x() * kWorldScale, -value.y() * kWorldScale};
}

}  // namespace

bool publishPath(TimelineNoteMarker& marker, const Path& path, const Segment& first, const Segment& last,
                 bool slideCode, bool touchGeometry)
{
    if (path.points.size() < 2 || path.length < 0.0001) return false;
    QVector<Area> areas;
    if (slideCode) {
        if (!codeAreas(path, first.start, last.end, areas)) return false;
    } else {
        sampledAreas(path, first, last, touchGeometry, areas);
    }
    if (areas.isEmpty()) return false;

    const double spacing = touchGeometry ? kBarSpacing : 0.47112;
    const int divisions = std::max(2, int(std::nearbyint(path.length / spacing)));
    const int sampleCount = std::max(192, divisions * 8);
    auto& points = marker.slideSegmentPoints.emplaceBack();
    auto& angles = marker.slideSegmentAngles.emplaceBack();
    points.reserve(sampleCount + 1);
    angles.reserve(sampleCount + 1);
    // MiaCode interpolates sample indices, so resample at equal distances.
    for (int i = 0; i <= sampleCount; ++i) {
        if ((i & 255) == 0) task::CancellationScope::checkpoint();
        double tangent = 0;
        points.append(logicalPoint(path.sample(double(i) / sampleCount, &tangent)));
        angles.append(tangent + 198);
    }

    auto& sequence = marker.slideJudgeSequences.emplaceBack();
    auto& entries = marker.slideSegmentPadEnterTimes.emplaceBack();
    auto& thresholds = marker.slideTrackAreaThresholds.emplaceBack();
    auto& checkpoints = marker.slideTrackAreaCheckpoints.emplaceBack();
    auto& cuts = marker.slideTrackAreaCutIndices.emplaceBack();
    auto& arrows = marker.slideTrackAreaPoints.emplaceBack();
    auto& rotations = marker.slideTrackAreaRotations.emplaceBack();
    double start = 0;
    int arrowIndex = 1;
    for (int i = 0; i < areas.size(); ++i) {
        const auto& area = areas.at(i);
        const double finish = std::clamp(area.finish / path.length, start, 1.0);
        auto& pads = sequence.emplaceBack();
        pads.append(padName(area.sensor));
        if (area.alternate >= 0) pads.append(padName(area.alternate));
        if (i > 0) {
            const double press = std::clamp(areas.at(i - 1).push / path.length, 0.0, 1.0);
            for (const auto& pad : std::as_const(pads)) entries.append({pad, press});
        }
        thresholds.append(start);
        auto& segmentArrows = arrows.emplaceBack();
        auto& segmentAngles = rotations.emplaceBack();
        // Half a bar pitch ahead of the star, regardless of path length.
        while (arrowIndex < divisions && (arrowIndex - 0.5) / divisions <= finish) {
            double tangent = 0;
            const double t = double(arrowIndex++) / divisions;
            segmentArrows.append(logicalPoint(path.sample(t, &tangent)));
            segmentAngles.append(tangent + 180);
        }
        auto& times = checkpoints.emplaceBack();
        auto& indices = cuts.emplaceBack();
        if (i + 1 < areas.size()) {
            times.append(std::clamp(area.push / path.length, 0.0, 1.0));
            indices.append(int(segmentArrows.size()));
        }
        start = finish;
    }
    if (entries.isEmpty()) entries.append({padName(last.end.sensor()), 1.0});
    const double critical = slideCode && areas.size() >= 2
        ? areas.at(areas.size() - 2).finish / path.length : 0.9;
    marker.slideSegmentCriticalProportions.append(std::clamp(critical, 0.0, 1.0));
    marker.slideNativeTrackLength += divisions;
    marker.slideRuntimeTrackLength += areas.size() + 1;
    if (marker.slideSegmentDurations.size() == 1) {
        marker.slideSegmentKeys.append(marker.slideDisplayKey);
    } else {
        const auto turn = first.shape == u"V" ? first.middle.text() : QString();
        marker.slideSegmentKeys.append(first.start.text() + first.shape + turn + first.end.text());
    }
    return true;
}

}  // namespace miacode::alpha::path

namespace miacode::alpha {

int startSensor(const TimelineNoteMarker& marker)
{
    if (!marker.slideJudgeSequences.isEmpty()) {
        const auto& sequence = marker.slideJudgeSequences.front();
        if (!sequence.isEmpty() && !sequence.front().isEmpty()) return sensorIndex(sequence.front().front());
    }
    if (!marker.touchPad.isEmpty()) return sensorIndex(marker.touchPad);
    if (marker.lane < 1 || marker.lane > 8) return -1;
    return marker.dZone ? marker.lane + 16 : marker.lane - 1;
}

int endSensor(const TimelineNoteMarker& marker)
{
    if (!marker.slideJudgeSequences.isEmpty()) {
        const auto& sequence = marker.slideJudgeSequences.back();
        if (!sequence.isEmpty() && !sequence.back().isEmpty()) return sensorIndex(sequence.back().front());
    }
    if (marker.endLane < 1 || marker.endLane > 8) return -1;
    if (marker.type == u"wifi" && marker.slideDisplayKey.endsWith(u'd')) return marker.endLane + 16;
    return marker.endLane - 1;
}

QString sensorPad(int sensor)
{
    return sensor >= 0 && sensor <= 32 ? path::padName(sensor) : QString();
}

}  // namespace miacode::alpha
