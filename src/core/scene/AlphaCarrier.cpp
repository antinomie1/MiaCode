// Borrowed-path note poses follow MajdataViewAlpha's TrajectoryCarrierDrop
// (GPL-3.0). Every pose depends on the requested chart second, including spin.
#include "core/scene/AlphaCarrier.h"

#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewHeadLayerState.h"
#include "core/scene/PreviewSceneConstants.h"
#include "core/scene/PreviewSkinSelectors.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace miacode::preview::scene {

namespace {

constexpr double kDegree = std::numbers::pi / 180;

QPointF rotate(QPointF p, double degrees)
{
    const double s = std::sin(degrees * kDegree);
    const double c = std::cos(degrees * kDegree);
    return {p.x() * c - p.y() * s, p.x() * s + p.y() * c};
}

double facing(QPointF point)
{
    return std::atan2(point.y(), point.x()) / kDegree + 90;
}

struct Pose {
    QPointF point;
    QPointF tangent;
};

Pose sample(const QVector<QPointF>& points, double progress, bool reverse)
{
    const double index = std::clamp(progress, 0.0, 1.0) * (points.size() - 1);
    // At a corner the hold faces the next segment in its direction of travel.
    const int left = std::clamp(reverse ? int(std::ceil(index)) - 1 : int(index), 0, int(points.size()) - 2);
    const QPointF delta = points.at(left + 1) - points.at(left);
    const double span = std::hypot(delta.x(), delta.y());
    const auto tangent = span > 1e-8 ? delta * ((reverse ? -1.0 : 1.0) / span) : QPointF(0, -1);
    return {points.at(left) + delta * (index - left), tangent};
}

struct Painter {
    const PreviewFrameState& state;
    const TimelineNoteMarker& marker;
    PreviewHeadLayerState& layer;
    PreviewHeadRenderAssetCache* cache;
    const AlphaVisual visual;
    const QPointF origin;
    const double scale;

    const QImage* own(QImage image)
    {
        auto owned = QSharedPointer<QImage>::create(std::move(image));
        layer.ownedImages.append(owned);
        return owned.data();
    }

    void sprite(const QImage* image, QPointF center, double width, double height,
                double angle, const QRectF& source = {}, bool cacheable = true)
    {
        if (!image || image->isNull() || width <= 0 || height <= 0) return;
        PreviewSpriteDescriptor descriptor;
        descriptor.image = image;
        descriptor.center = center;
        descriptor.width = width * scale;
        descriptor.height = height * scale;
        descriptor.rotationDegrees = angle;
        descriptor.sourceRect = source;
        descriptor.cacheable = cacheable;
        if (marker.isMine && state.render.useMineSkin) descriptor.effect = PreviewAnimatedSpriteEffect::MineGray;
        else if (marker.isBreak) descriptor.effect = PreviewAnimatedSpriteEffect::BreakAnimate;
        applyAlphaVisual(descriptor, visual);
        layer.sprites.append(descriptor);
    }

    const QImage* withEx(const QImage* image, const QImage& overlay, bool hold)
    {
        if (!marker.isEx || !image || image->isNull() || overlay.isNull()) return image;
        const QColor tint = marker.isBreak ? QColor(245, 158, 11)
            : marker.isEach ? QColor(255, 240, 92)
            : marker.tapUsesStarMaterial ? QColor(111, 182, 255) : QColor(255, 159, 214);
        const double mix = hold ? 0.85 : 0.82;
        const double lighten = hold ? 0.20 : 0.18;
        const bool overlayOnly = hold && image == alphaImage(state, marker.headImagePath);
        if (cache) return cache->composedImage(*image, overlay, tint, mix, lighten, overlayOnly);
        return own(composeOverlayImage(*image, overlay, mix, lighten, &tint, overlayOnly));
    }

    void guide(QPointF point)
    {
        const double radius = std::hypot(point.x(), point.y());
        if (radius <= 0.05) return;
        const auto* image = selectTapNoteGuideImage(state.skin, marker, state.render.useMineSkin);
        if (!image || image->isNull()) return;
        PreviewSpriteDescriptor line;
        line.image = image;
        line.center = origin;
        const double ratio = radius / kNoteGuideSourceRadius * scale;
        line.width = image->width() * ratio;
        line.height = image->height() * ratio;
        line.rotationDegrees = facing(point);
        line.opacity = visual.opacity;
        line.tint = visual.color;
        if (marker.isMine && state.render.useMineSkin) line.effect = PreviewAnimatedSpriteEffect::MineGray;
        layer.sprites.append(line);
    }

    void tap(QPointF head, QPointF start, const QImage* custom)
    {
        const auto& skin = state.skin;
        const bool star = marker.tapUsesStarMaterial;
        const QImage* base = selectTapImage(skin, marker, state.render.useMineSkin);
        if (star) {
            // $$ means a rotating single star on a carrier.
            base = marker.isBreak ? &skin.starBreakImage : marker.isEach ? &skin.starEachImage : &skin.starImage;
            if (state.render.useMineSkin && marker.isMine && !skin.starMineImage.isNull()) base = &skin.starMineImage;
        }
        const auto* image = withEx(custom ? custom : base, star ? skin.starExImage : skin.tapExImage, false);
        if (!image || image->isNull()) return;
        const double tapSize = skin.tapImage.isNull() ? preview_skin::kDefaultTapTargetWidth
                                                     : skin.tapImage.width() * kSkinAssetScale;
        const double width = tapSize * (star ? kSlideSpawnStarRelativeScale : 1.0);
        const double height = width * image->height() / image->width();
        const double spin = marker.tapStarDouble ? 400.0 * (state.playheadSeconds - marker.second) : 0.0;
        sprite(image, head, width, height, star ? facing(start) - spin : 0.0, {}, !marker.isEx || cache);
    }

    void hold(QPointF head, QPointF tangent, const QImage* custom)
    {
        const auto* base = custom ? custom : selectHoldImage(state.skin, marker, state.render.useMineSkin);
        const auto* image = withEx(base, state.skin.holdExImage, true);
        if (!image || image->isNull()) return;
        const double length = alphaHoldLength(state, marker);
        const double width = kHoldTargetWidth + 0.5;
        const QPointF axis = rotate(tangent, -visual.angle) * (scale * visual.sizeY);
        const double angle = facing(tangent);
        const bool reusable = !marker.isEx || cache;
        const QPointF tail = head - axis * length;
        const auto center = (head + tail) / 2;
        const auto emitSlices = [&](const QImage* layerImage) {
            const int w = layerImage->width();
            const int h = layerImage->height();
            const int cap = std::max(1, std::min(h / 2, qRound(double(h) * preview_skin::kHoldCapSliceRatioNumerator
                                                              / preview_skin::kHoldCapSliceRatioDenominator)));
            const double total = custom ? length + kAlphaHoldEndsHeight : length + 2 * cap * width / w;
            const double capHeight = std::min(total / 2, cap * width / w);
            const double body = total - 2 * capHeight;
            const auto ends = axis * ((body + capHeight) / 2);
            if (body > 0)
                sprite(layerImage, center, width, body, angle,
                       custom && h > 2 * cap ? QRectF(0, cap, w, h - 2 * cap) : QRectF(0, h / 2, w, 1), reusable);
            sprite(layerImage, center + ends, width, capHeight, angle, QRectF(0, 0, w, cap), reusable);
            sprite(layerImage, center - ends, width, capHeight, angle, QRectF(0, h - cap, w, cap), reusable);
        };
        if (custom && image != custom) emitSlices(custom);
        emitSlices(image);
        if (length > 0.05) {
            const auto* end = selectHoldEndNoteGuideImage(state.skin, marker, state.render.useMineSkin);
            if (end) sprite(end, tail, end->width(), end->height(), angle);
        }
    }

    void touch(QPointF head, double progress, const QImage* custom)
    {
        const auto& skin = state.skin;
        const bool held = marker.type == u"touch_hold";
        const bool br = marker.isBreak && !marker.isMine;
        const auto* fan = br ? &skin.touchCornerBreakImage
            : marker.isEach ? &skin.touchCornerEachImage : &skin.touchCornerImage;
        const QImage* holdFans[] = {
            br ? &skin.touchHoldBreak0Image : &skin.touchHold0Image,
            br ? &skin.touchHoldBreak1Image : &skin.touchHold1Image,
            br ? &skin.touchHoldBreak2Image : &skin.touchHold2Image,
            br ? &skin.touchHoldBreak3Image : &skin.touchHold3Image
        };
        const double residual = std::clamp(0.42 - std::exp(3.2 * (progress - 1) - 0.85), 0.0, 0.4);
        const double radius = held ? std::sqrt(2.0) * kTouchHoldClosedOffset : (0.226 + residual) * 50;
        for (int i = 3; i >= 0; --i) {
            const auto* base = held ? holdFans[i] : fan;
            const auto* image = custom ? custom : base;
            const double angle = i * 90 + (held ? 45 : 0);
            auto offset = rotate({0, -radius}, angle);
            offset.rx() *= visual.sizeX;
            offset.ry() *= visual.sizeY;
            const double width = base->width() * kTouchAssetScale;
            const double height = custom ? width * custom->height() / custom->width()
                                         : base->height() * kTouchAssetScale;
            sprite(image, head + rotate(offset, -visual.angle) * scale, width, height, angle - 180);
        }
        const auto& point = br ? skin.touchPointBreakImage : marker.isEach ? skin.touchPointEachImage : skin.touchPointImage;
        sprite(&point, head, point.width() * kTouchAssetScale, point.height() * kTouchAssetScale, 0);
        if (!held) return;
        const auto& ring = br ? skin.touchHoldBreakBorderImage : skin.touchHoldBorderImage;
        const double elapsed = (state.playheadSeconds - marker.second) / (marker.endSecond - marker.second);
        if (ring.isNull() || elapsed <= 0) return;
        QImage sector(ring.size(), QImage::Format_ARGB32_Premultiplied);
        sector.fill(Qt::transparent);
        QPainter painter(&sector);
        const QRectF bounds(sector.rect());
        QPainterPath wedge;
        wedge.moveTo(bounds.center());
        wedge.arcTo(bounds, 90, -360 * elapsed);
        wedge.closeSubpath();
        painter.setClipPath(wedge);
        painter.drawImage(0, 0, ring);
        painter.end();
        sprite(own(std::move(sector)), head, ring.width() * kTouchAssetScale, ring.height() * kTouchAssetScale, 0, {}, false);
    }
};

}  // namespace

void appendAlphaCarriers(const PreviewFrameState& state, const QRectF& playfieldRect,
                         PreviewHeadLayerState& layer, PreviewHeadRenderAssetCache* cache)
{
    if (!state.alphaScene) return;
    const auto& indices = alphaCarrierIndices(state);
    const double scale = playfieldRect.width() / kLogicalCanvasSize;
    for (int index : indices) {
        const auto& marker = state.noteMarkers.at(index);
        if (state.playheadSeconds < marker.second || state.playheadSeconds > marker.endSecond
            || marker.slideSegmentPoints.isEmpty() || marker.endSecond <= marker.second) continue;
        const auto& path = marker.slideSegmentPoints.front();
        if (path.size() < 2) continue;
        const auto visual = alphaVisual(state, marker);
        if (visual.opacity <= 0) continue;
        const double progress = (alphaSlideSecond(state, marker) - marker.second) / (marker.endSecond - marker.second);
        const auto pose = sample(path, progress, marker.type == u"hold" && alphaSlideBackward(state, marker));
        const auto* image = marker.headImagePath.isEmpty() ? nullptr : alphaImage(state, marker.headImagePath);
        Painter painter{state, marker, layer, cache, visual, playfieldRect.center(), scale};
        const QPointF head = painter.origin + pose.point * scale;
        if (marker.type == u"touch" || marker.type == u"touch_hold") {
            painter.touch(head, progress, image);
        } else {
            painter.guide(pose.point);
            if (marker.type == u"hold") painter.hold(head, pose.tangent, image);
            else painter.tap(head, path.front(), image);
        }
    }
}

}  // namespace miacode::preview::scene
