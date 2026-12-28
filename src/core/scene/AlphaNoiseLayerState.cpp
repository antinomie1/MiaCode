// NoiseZoneGeometry, NoiseZoneTimeline and NoiseZoneController adapted from
// MajdataViewAlpha (GPL-3.0). Cell geometry is in the original Y-up field.
#include "core/scene/AlphaNoiseLayerState.h"

#include "core/chart/alpha/AlphaSensors.h"
#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewFrameState.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace miacode::preview::scene {
namespace {

using Polygon = QVector<QPointF>;
using Vertex = AlphaNoiseFrame::Vertex;
constexpr int sensorCount = 33;
constexpr double radius = 4.8;
constexpr double epsilon = 1e-8;
template<class T> using Sensors = std::array<T, sensorCount>;

double dot(QPointF a, QPointF b)
{
    return QPointF::dotProduct(a, b);
}

QPointF normal(QPointF v)
{
    const double length = std::sqrt(dot(v, v));
    return length > epsilon ? QPointF(-v.y(), v.x()) / length : QPointF();
}

bool near(QPointF a, QPointF b)
{
    return dot(a - b, a - b) < 1e-6;
}

Polygon clip(const Polygon& source, QPointF n, double limit)
{
    Polygon result;
    if (source.isEmpty()) return result;
    auto before = source.last();
    double previous = dot(before, n) - limit;
    for (QPointF current : source) {
        const double distance = dot(current, n) - limit;
        if ((previous <= 0) != (distance <= 0))
            result.append(before + (current - before) * (previous / (previous - distance)));
        if (distance <= 0) result.append(current);
        before = current;
        previous = distance;
    }
    for (int i = int(result.size()) - 1; i >= 0 && result.size() > 1; --i) {
        const auto edge = result.at(i) - result.at((i + 1) % result.size());
        if (dot(edge, edge) < epsilon) result.removeAt(i);
    }
    return result;
}

struct Cell {
    Polygon points;
    QVector<int> neighbors;
};

int adjacent(int owner, QPointF a, QPointF b)
{
    const QPointF outside = (a + b) * .5 - normal(b - a) * .003;
    if (dot(outside, outside) >= radius * radius) return -1;
    const auto& centers = alpha::sensorCenters();
    int nearest = owner;
    double distance = std::numeric_limits<double>::max();
    for (int i = 0; i < sensorCount; ++i) {
        const auto delta = centers[i] - outside;
        const double d2 = dot(delta, delta);
        if (d2 < distance) {
            distance = d2;
            nearest = i;
        }
    }
    return nearest == owner ? -1 : nearest;
}

const Sensors<Cell>& cells()
{
    static const auto partition = [] {
        Sensors<Cell> result;
        Polygon ring;
        for (int i = 0; i < 128; ++i) {
            const double theta = std::numbers::pi * i / 64;
            ring.append(QPointF(std::cos(theta), std::sin(theta)) * radius);
        }
        const auto& centers = alpha::sensorCenters();
        for (int i = 0; i < sensorCount; ++i) {
            auto& cell = result[i];
            cell.points = ring;
            const QPointF p = centers[i];
            for (int j = 0; j < sensorCount; ++j) {
                if (i == j) continue;
                const QPointF q = centers[j];
                cell.points = clip(cell.points, q - p, (dot(q, q) - dot(p, p)) * .5);
            }
            for (int k = 0; k < cell.points.size(); ++k)
                cell.neighbors.append(adjacent(i, cell.points[k], cell.points[(k + 1) % cell.points.size()]));
        }
        return result;
    }();
    return partition;
}

struct Style {
    QColor color;
    QPointF scale{1, 1};
    double opacity = 1;
};

Polygon scaled(Polygon polygon, int index, const Style& style)
{
    const QPointF center = alpha::sensorCenters()[index];
    for (auto& p : polygon) {
        const QPointF delta = p - center;
        p = center + QPointF(delta.x() * style.scale.x(), delta.y() * style.scale.y());
    }
    return polygon;
}

void mergeWarnings(Sensors<double>& warnings)
{
    Sensors<bool> visited{};
    for (int seed = 0; seed < sensorCount; ++seed) {
        if (visited[seed] || warnings[seed] <= 0) continue;
        Sensors<int> group{};
        group[0] = seed;
        visited[seed] = true;
        int count = 1;
        double maximum = warnings[seed];
        for (int n = 0; n < count; ++n) {
            for (int neighbor : cells()[group[n]].neighbors) {
                if (neighbor < 0 || visited[neighbor] || warnings[neighbor] <= 0) continue;
                group[count++] = neighbor;
                visited[neighbor] = true;
                maximum = std::max(maximum, warnings[neighbor]);
            }
        }
        for (int n = 0; n < count; ++n) warnings[group[n]] = maximum;
    }
}

struct Edge {
    int sensor;
    QPointF start;
    QPointF end;
};

void outline(QVector<Vertex>& output, const Polygon& points, QColor color)
{
    const int n = int(points.size());
    if (n < 3) return;
    Polygon inset;
    for (int i = 0; i < n; ++i) {
        const QPointF a = normal(points[i] - points[(i + n - 1) % n]);
        const QPointF b = normal(points[(i + 1) % n] - points[i]);
        const QPointF sum = a + b;
        const QPointF miter = dot(sum, sum) < 1e-6 ? b : sum / std::sqrt(dot(sum, sum));
        inset.append(points[i] + miter * (.022 / std::max(.35, dot(miter, b))));
    }
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        output.append({points[i], color});
        output.append({points[j], color});
        output.append({inset[j], color});
        output.append({points[i], color});
        output.append({inset[j], color});
        output.append({inset[i], color});
    }
}

void makeWarnings(AlphaNoiseFrame& frame, Sensors<double>& warnings,
                  const Sensors<Style>& styles, double time)
{
    mergeWarnings(warnings);
    const double shine = .06 * (1 + .5 * std::sin(time * 37.9));
    const double flash = .35 * std::pow(shine / .09, 2);
    QVector<Edge> edges;
    for (int i = 0; i < sensorCount; ++i) {
        if (warnings[i] <= 0) continue;
        const Style& style = styles[i];
        const auto points = scaled(cells()[i].points, i, style);
        QColor tint = style.color.isValid() ? style.color : QColor(Qt::white);
        tint.setAlphaF(warnings[i] * style.opacity);
        for (int v = 1; v + 1 < points.size(); ++v) {
            for (int corner : {0, v, v + 1})
                frame.warnings.append({points[corner], tint, float(shine * style.opacity), true});
        }
        for (int k = 0; k < points.size(); ++k) {
            const auto a = points[k];
            const auto b = points[(k + 1) % points.size()];
            if (near(a, b)) continue;
            const int neighbor = adjacent(i, a, b);
            if (neighbor < 0 || warnings[neighbor] <= 0) edges.append({i, a, b});
        }
    }
    // Stitch the exposed edges only. This preserves holes in a ring of
    // selected cells, unlike taking the convex hull of a connected group.
    while (!edges.isEmpty()) {
        const Edge first = edges.takeFirst();
        Polygon points{first.start};
        QPointF next = first.end;
        while (!near(next, first.start)) {
            points.append(next);
            auto edge = std::find_if(edges.begin(), edges.end(), [&](const Edge& e) { return near(e.start, next); });
            if (edge == edges.end()) break;
            next = edge->end;
            edges.erase(edge);
        }
        const auto& style = styles[first.sensor];
        const auto c = style.color.isValid() ? style.color : QColor::fromRgbF(1, .33018857, .33018857);
        const auto highlight = [flash](double x) { return x + (1 - x) * flash; };
        outline(frame.warnings, points, QColor::fromRgbF(
            highlight(c.redF()), highlight(c.greenF()), highlight(c.blueF()),
            warnings[first.sensor] * style.opacity));
    }
}

struct Span {
    double start;
    double end;
};
using Timeline = Sensors<QVector<Span>>;

const Span* activeAt(const QVector<Span>& ranges, double time)
{
    const auto it = std::upper_bound(ranges.cbegin(), ranges.cend(), time,
        [](double t, const Span& span) { return t < span.start; });
    return it != ranges.cbegin() && time < (it - 1)->end ? &*(it - 1) : nullptr;
}

void makeActive(AlphaNoiseFrame& frame, int index, const Timeline& timeline,
                const Span& span, const Style& style, double time)
{
    const auto& cell = cells()[index];
    QColor tint = style.color.isValid() ? style.color : QColor(Qt::red);
    tint.setAlphaF(style.opacity);
    const auto add = [&](Polygon points) {
        if (points.size() >= 3) frame.active.append({scaled(std::move(points), index, style), tint});
    };
    const double length = span.end - span.start;
    const double duration = length <= .25 ? 0 : std::min(.24, length * .3);
    const bool enter = time < span.start + duration;
    const bool leave = time > span.end - duration;
    if (!enter && !leave) {
        add(cell.points);
        return;
    }
    const double boundary = enter ? span.start : span.end;
    const double t = std::clamp(std::abs(time - boundary) / duration, 0.0, 1.0);
    const double eased = t * t * (3 - 2 * t);
    bool anchored = false;
    for (int v = 0; v < cell.neighbors.size(); ++v) {
        const int neighbor = cell.neighbors[v];
        if (neighbor < 0) continue;
        const auto* other = activeAt(timeline[neighbor], boundary);
        if (!other || other->start >= boundary) continue;
        anchored = true;
        if (eased <= 0) continue;
        const auto a = cell.points[v];
        const auto b = cell.points[(v + 1) % cell.points.size()];
        const auto inward = normal(b - a);
        double depth = 0;
        for (const auto& p : cell.points) depth = std::max(depth, dot(p - a, inward));
        add(clip(cell.points, inward, dot(a, inward) + depth * eased));
    }
    if (anchored) return;
    auto points = cell.points;
    if (leave) {
        const auto center = alpha::sensorCenters()[index];
        for (auto& p : points) p = center + (p - center) * eased;
    }
    add(std::move(points));
}

}  // namespace

struct AlphaNoiseLayerState::Data {
    Timeline spans;
    // Filters are prepared on the GUI thread, before updatePaintNode sets
    // up its render-thread scene. Keep just the noise events and their motion
    // data here. No rendering assets or ordinary notes are duplicated.
    std::unique_ptr<PreviewFrameState> context;
    const TimelineNoteMarker* source = nullptr;
    qsizetype count = 0;
    quint64 revision = 0;
    quint64 generation = 0;
};

AlphaNoiseLayerState::AlphaNoiseLayerState() = default;
AlphaNoiseLayerState::~AlphaNoiseLayerState() = default;

bool AlphaNoiseLayerState::sync(const PreviewFrameState* state)
{
    if (!state || state->noteMarkers.isEmpty()) {
        const bool changed = bool(d);
        d.reset();
        return changed;
    }
    const auto& markers = state->noteMarkers;
    if (d && d->source == markers.constData() && d->count == markers.size()
        && d->revision == state->sceneContentRevision && d->generation == state->sceneStorageGeneration
        && (!d->context || (d->context->render.touchFlowSpeed == state->render.touchFlowSpeed
                            && d->context->alphaEvents.constData() == state->alphaEvents.constData())))
        return false;
    d = std::make_unique<Data>();
    d->source = markers.constData();
    d->count = markers.size();
    d->revision = state->sceneContentRevision;
    d->generation = state->sceneStorageGeneration;
    for (const auto& marker : markers) {
        if (marker.type != u"noise") continue;
        const int sensor = alpha::sensorIndex(marker.touchPad);
        if (sensor < 0) continue;
        if (!d->context) d->context = std::make_unique<PreviewFrameState>();
        auto& noise = d->context->noteMarkers;
        noise.append(marker);
        noise.last().parseOrder = int(noise.size()) - 1;
        auto& spans = d->spans[sensor];
        if (marker.endSecond <= marker.second) continue;
        if (!spans.isEmpty() && spans.back().end >= marker.second)
            spans.back().end = std::max(spans.back().end, marker.endSecond);
        else
            spans.append({marker.second, marker.endSecond});
    }
    if (d->context) {
        d->context->alphaEvents = state->alphaEvents;
        d->context->render = state->render;
        d->context->alphaScene = prepareAlphaScene(*d->context);
    }
    return true;
}

std::shared_ptr<const AlphaNoiseFrame> AlphaNoiseLayerState::evaluate(const PreviewFrameState& state)
{
    if (!d || !d->context) return {};
    const double now = state.playheadSeconds;
    d->context->playheadSeconds = now;
    const auto& context = *d->context;
    Sensors<double> warnings{};
    Sensors<const TimelineNoteMarker*> selected{};
    for (const auto& marker : context.noteMarkers) {
        if (now >= marker.endSecond) continue;
        const int sensor = alpha::sensorIndex(marker.touchPad);
        auto& choice = selected[sensor];
        if (now >= marker.second) {
            choice = &marker;
            warnings[sensor] = 0;
        } else if (!choice || now < choice->second) {
            const double progress = alphaTouchWarningProgress(context, marker);
            if (progress < 0) continue;
            warnings[sensor] = std::max(warnings[sensor], 1 - .55 * std::min(1.0, progress));
            if (!choice) choice = &marker;
        }
    }
    if (std::none_of(selected.begin(), selected.end(), [](auto p) { return p != nullptr; })) return {};
    auto frame = std::make_shared<AlphaNoiseFrame>();
    frame->layoutScale = state.render.layoutSquareScale;
    Sensors<Style> styles;
    bool warning = false;
    for (int i = 0; i < sensorCount; ++i) {
        if (!selected[i]) continue;
        const auto visual = alphaVisual(context, *selected[i]);
        styles[i] = {visual.color, {visual.sizeX, visual.sizeY}, std::clamp(double(visual.opacity), 0.0, 1.0)};
        if (const Span* span = activeAt(d->spans[i], now))
            makeActive(*frame, i, d->spans, *span, styles[i], now);
        else
            warning = true;
    }
    if (warning) makeWarnings(*frame, warnings, styles, now);
    return frame;
}

}  // namespace miacode::preview::scene
