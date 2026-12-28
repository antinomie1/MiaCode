// ActiveBlock mask composition adapted from MajdataViewAlpha's
// NoiseZoneImageEffect and AlphaNoiseComposite (Phira-Pro, GPL-3.0).
#include "preview/quick_scene/AlphaNoiseInternal.h"

#include "core/scene/AlphaFilterTimeline.h"
#include "core/scene/AlphaNoiseLayerState.h"
#include "core/scene/PreviewSceneConstants.h"
#include "core/video/PreviewVideoGeometryConfig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace miacode::preview::scene::noise {

namespace {

constexpr int grainSide = 256;

// Fixed, procedural block noise (R) and sparse point highlights (G). No
// texture files, runtime RNG or dependence on the order of frames drawn.
double randomAt(int x, int y)
{
    quint32 h = quint32(x) * 0x9e3779b1u + quint32(y) * 0x85ebca6bu + 0x47d28129u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return double(h & 65535u) / 65535;
}

double fieldScale(const AlphaNoiseFrame& frame, QSize size)
{
    const double side = preview_video::layoutSquareSideForStage(QRectF(QPointF(), QSizeF(size)), frame.layoutScale);
    return side / kLogicalCanvasSize * kLogicalDistanceEdge / 4.8;
}

QPointF rotated(QPointF point, double degrees)
{
    if (degrees == 0) return point;
    const double angle = degrees * std::numbers::pi / 180;
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {point.x() * c - point.y() * s, point.x() * s + point.y() * c};
}

int mirror(float f)
{
    const float uv = 1.f - std::abs((f * .5f - std::floor(f * .5f)) * 2.f - 1.f);
    return std::clamp(int(uv * grainSide), 0, grainSide - 1);
}

float displace(const QRgb* map, float x, float y)
{
    return float(qRed(map[mirror(y) * grainSide + mirror(x)])) / 255.f - .5f;
}

// Convex scanline fill, sampling at pixel centers. Keep the first owner in
// overlaps so a bridge exported from two sides cannot apply its opacity twice.
void raster(const AlphaFilterFrame& frame, const AlphaNoiseFrame::Region& region,
            int id, QSize pixels, QSize size, QVector<int>& owners)
{
    const int width = size.width();
    const int height = size.height();
    QVector<QPointF> points;
    double top = height;
    double bottom = 0;
    for (auto point : region.polygon) {
        const auto uv = screenUv(frame, point, pixels);
        const QPointF p(uv.x() * width, uv.y() * height);
        if (!std::isfinite(p.x()) || !std::isfinite(p.y())) return;
        points.append(p);
        top = std::min(top, p.y());
        bottom = std::max(bottom, p.y());
    }
    if (points.size() < 3) return;
    for (int y = int(std::max(0.0, top)); y < height && y + .5 < bottom; ++y) {
        double left = width, right = 0;
        auto a = points.constLast();
        for (const QPointF b : std::as_const(points)) {
            if ((a.y() <= y + .5) != (b.y() <= y + .5)) {
                const double x = a.x() + (b.x() - a.x()) * ((y + .5 - a.y()) / (b.y() - a.y()));
                left = std::min(left, x);
                right = std::max(right, x);
            }
            a = b;
        }
        for (int x = int(std::max(0.0, std::ceil(left - .5))); x < width && x + .5 <= right; ++x) {
            int& owner = owners[y * width + x];
            if (owner < 0) owner = id;
        }
    }
}

QImage paddedStyles(const QVector<AlphaNoiseFrame::Region>& regions, QVector<int>& owners, QSize size)
{
    // Extend the nearest original style eight taxicab steps beyond the mask.
    // Do this only after seeding the displaced shape. Padding must not fill
    // a hole or move a sensor boundary.
    QVector<int> queue;
    queue.reserve(owners.size());
    for (int i = 0; i < owners.size(); ++i)
        if (owners[i] >= 0) queue.append(i);
    const int width = size.width();
    const auto spread = [&](int from, int to) {
        if (owners[to] >= 0) return;
        owners[to] = owners[from];
        queue.append(to);
    };
    int head = 0;
    for (int step = 0; step < 8; ++step) {
        const int end = int(queue.size());
        while (head < end) {
            const int i = queue[head++];
            if (i % width > 0) spread(i, i - 1);
            if (i % width + 1 < width) spread(i, i + 1);
            if (i >= width) spread(i, i - width);
            if (i + width < owners.size()) spread(i, i + width);
        }
    }
    QImage styles(size, QImage::Format_ARGB32_Premultiplied);
    auto* rgba = reinterpret_cast<QRgb*>(styles.bits());
    for (int i = 0; i < owners.size(); ++i)
        rgba[i] = owners[i] < 0 ? 0 : qPremultiply(regions[owners[i]].style.rgba());
    return styles;
}

QVector<quint8> seedDistance(const QVector<int>& owners, QSize size, float time)
{
    const auto* map = reinterpret_cast<const QRgb*>(grain().constBits());
    const int w = size.width();
    const int h = size.height();
    const int stride = w * 2;
    QVector<quint8> distances(stride * h * 2, 7);
    constexpr float d = .70703125f;
    const float shift = d * (time / 20.f * 2.59f);
    for (int y = 0; y < h; ++y) {
        const float v = (y + .5f) / h;
        for (int x = 0; x < w; ++x) {
            const float u = (x + .5f) / w;
            const float a = displace(map, u * 2.13f + shift, v * 1.02f + shift);
            const float b = displace(map, u * 2.13f - shift, v * 1.02f + shift);
            const int sx = std::clamp(int((u + (a - b) * d * .1f) * w), 0, w - 1);
            const int sy = std::clamp(int((v + (a + b) * d * .1f) * h), 0, h - 1);
            if (owners[sy * w + sx] < 0) continue;
            const int p = 2 * (y * stride + x);
            distances[p] = distances[p + 1] = distances[p + stride] = distances[p + stride + 1] = 0;
        }
    }
    return distances;
}

QImage glow(QVector<quint8> distance, QSize size)
{
    // A 3x3 max filter adds exactly one Chebyshev ring per pass. Two
    // distance sweeps recover all six rings without six GPU render targets.
    const int w = size.width();
    const int h = size.height();
    auto* p = distance.data();
    for (int step : {1, -1}) {
        for (int y = step > 0 ? 0 : h - 1; y >= 0 && y < h; y += step) {
            const bool row = y - step >= 0 && y - step < h;
            for (int x = step > 0 ? 0 : w - 1; x >= 0 && x < w; x += step) {
                const int i = y * w + x;
                if (p[i] == 0) continue;
                int value = p[i];
                if (x - step >= 0 && x - step < w) value = std::min(value, p[i - step] + 1);
                if (row) {
                    const int other = i - step * w;
                    value = std::min(value, p[other] + 1);
                    if (x > 0) value = std::min(value, p[other - 1] + 1);
                    if (x + 1 < w) value = std::min(value, p[other + 1] + 1);
                }
                p[i] = quint8(value);
            }
        }
    }
    static const auto palette = [] {
        std::array<QRgb, 8> colors;
        double total = 0;
        for (int k = 1; k <= 6; ++k) total += std::pow(k, 2.65);
        colors[0] = qRgb(255, 0, 0);
        for (int k = 1; k <= 6; ++k) {
            const double weight = std::pow(7 - k, 2.65) / total;
            colors[k] = qRgb(0, k == 1 ? 255 : 0, weight >= .01 ? qRound(weight * 255) : 0);
        }
        colors[7] = qRgb(0, 0, 0);
        return colors;
    }();
    QImage masks(size, QImage::Format_RGB32);
    auto* output = reinterpret_cast<QRgb*>(masks.bits());
    for (int i = 0; i < distance.size(); ++i) output[i] = palette[p[i]];
    return masks;
}

}  // namespace

const QImage& grain()
{
    static const auto image = [] {
        QImage texture(grainSide, grainSide, QImage::Format_RGB32);
        for (int y = 0; y < grainSide; ++y) {
            auto* pixels = reinterpret_cast<QRgb*>(texture.scanLine(y));
            for (int x = 0; x < grainSide; ++x) {
                // Keep the block field close to neutral gray so the displaced
                // boundary stays connected even on the smallest sensors.
                const double value = .22 + .28 * randomAt(x / 9, y / 7)
                    + .18 * randomAt(x / 4 + 37, y / 3 + 13) + .10 * randomAt(x + 97, y + 121);
                const double point = randomAt(x + 531, y / 2 + 757);
                const double spark = point < .98 ? 0 : .09 + .91 * std::pow((point - .98) * 50, 3);
                pixels[x] = qRgb(qRound(255 * value), qRound(255 * spark), 0);
            }
        }
        return texture;
    }();
    return image;
}

QPointF stagePoint(const AlphaNoiseFrame& frame, QPointF point, QSize size)
{
    const auto scaled = point * fieldScale(frame, size);
    return {size.width() * .5 + scaled.x(), size.height() * .5 - scaled.y()};
}

QPointF screenUv(const AlphaFilterFrame& frame, QPointF point, QSize size)
{
    // Same order as the note-layer transform, in Y-up coordinates. The
    // captured source already includes zoom and the chart-space transforms.
    const int w = size.width();
    const int h = size.height();
    QPointF p = rotated(point * fieldScale(*frame.noise, size) * frame.zoom, frame.rotation)
        + QPointF(w * frame.movement.x(), h * frame.movement.y());
    if (frame.mirrored) p = rotated({p.x(), -p.y()}, 2 * frame.mirrorAngle);
    return {.5 + p.x() / w, .5 + p.y() / h};
}

Masks composeMasks(const AlphaFilterFrame& frame, QSize pixels)
{
    const QSize base(std::max(1, pixels.width() / 8), std::max(1, pixels.height() / 8));
    const auto& regions = frame.noise->active;
    QVector<int> owners(base.width() * base.height(), -1);
    for (int i = 0; i < regions.size(); ++i) raster(frame, regions[i], i, pixels, base, owners);
    const auto mask = glow(seedDistance(owners, base, float(frame.second)), base * 2);
    return {mask, paddedStyles(regions, owners, base)};
}

}  // namespace miacode::preview::scene::noise
