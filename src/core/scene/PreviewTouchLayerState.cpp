#include "core/chart/alpha/AlphaInheritance.h"
#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewTouchLayerState.h"
#include "core/scene/PreviewJudgeOverlayShared.h"

#include "core/scene/PreviewAnimatedSpriteHelpers.h"
#include "core/scene/PreviewOpacityCurves.h"
#include "core/scene/PreviewSceneConstants.h"
#include "core/scene/PreviewSceneMath.h"

#include <QHash>

namespace miacode::preview::scene {

PreviewTouchLayerState buildPreviewTouchLayerState(
    const PreviewFrameState& state,
    const PreviewActiveMarkerView& markers,
    const QRectF& playfieldRect
)
{
    PreviewTouchLayerState layerState;
    QHash<quint64, QVector<int>> sensorMarkers;
    sensorMarkers.reserve(16);
    // Per-marker touch timing: hsMultiplier scales touchFlowSpeed, no
    // upper clamp on the effective speed (Q4).
    // Per-type sign policy: touch takes the HS magnitude (never reverses;
    // only tap/star/each-line honor a negative HS). qAbs makes that explicit.
    const auto markerTouchTiming = [&state](double hsMultiplier) {
        return previewTouchTimingForEffectiveFlowSpeed(
            static_cast<qreal>(state.render.touchFlowSpeed * qAbs(hsMultiplier)));
    };

    for (int markerIndex = 0; markerIndex < markers.size(); ++markerIndex) {
        const TimelineNoteMarker& marker = markers.markerAt(markerIndex);
        if ((marker.isMine || marker.headMine) && mineHitBy(state, marker, state.playheadSeconds)) continue;
        if (marker.type != QLatin1String("touch")) {
            continue;
        }
        const qreal deltaSeconds = state.alphaScene ? alphaTouchDelta(state, marker)
            : static_cast<qreal>(state.playheadSeconds - marker.second);
        const PreviewTouchTiming touchTiming = markerTouchTiming(state.alphaScene ? 1. : marker.hsMultiplier);
        if (deltaSeconds <= -touchTiming.durationSeconds || deltaSeconds >= (marker.noiseJudgment ? marker.noiseJudgment->delay : 0.)) {
            continue;
        }
        // FAKE renders its petals, but never joins the sensor's queue.
        if (!marker.fakeHead) sensorMarkers[touchRegionKey(marker)].append(markerIndex);
    }
    // View registers each real Touch on its first visible frame. With
    // per-note HS a later hit can join the sensor queue before an earlier one.
    for (auto it = sensorMarkers.begin(); it != sensorMarkers.end(); ++it) {
        std::sort(it->begin(), it->end(), [&markers, &state](int a, int b) {
            const auto& lhs = markers.markerAt(a);
            const auto& rhs = markers.markerAt(b);
            if (state.alphaScene) {
                const auto first = alphaVisibleStart(state, lhs);
                const auto second = alphaVisibleStart(state, rhs);
                if (first != second) return first < second;
                if (lhs.second == rhs.second) return lhs.parseOrder < rhs.parseOrder;
            }
            return lhs.second < rhs.second;
        });
    }

    const qreal canvasScale = playfieldRect.width() / kLogicalCanvasSize;
    PreviewSpriteDescriptors justFrames;
    AlphaVisual visual;
    bool mine = false;
    QPointF origin;
    const auto appendSprite = [&layerState, &visual, &origin, &state, &mine, &playfieldRect](
                                  const QImage* image,
                                  const QPointF& center,
                                  qreal width,
                                  qreal height,
                                  qreal rotation,
                                  qreal opacity,
                                  PreviewAnimatedSpriteEffect effect = PreviewAnimatedSpriteEffect::None,
                                  bool cacheable = true,
                                  const TimelineNoteMarker* queued = nullptr
                              ) {
        if (image == nullptr || image->isNull() || opacity <= 0.0 || width <= 0.0 || height <= 0.0) {
            return;
        }
        PreviewSpriteDescriptor sprite;
        sprite.image = image;
        sprite.center = center;
        sprite.width = width;
        sprite.height = height;
        sprite.rotationDegrees = rotation;
        sprite.opacity = opacity;
        const bool gray = queued ? state.render.useMineSkin && queued->isMine : mine;
        sprite.effect = gray ? PreviewAnimatedSpriteEffect::MineGray : effect;
        sprite.cacheable = cacheable;
        if (state.alphaScene) {
            if (queued) {
                // TouchDrop owns its overlap frame. Keep its own radius
                // and fade-in even though the front Touch emits the sprite.
                sprite.center = mapLogicalPointToRect(alpha::displayTouchPoint(*queued), playfieldRect);
                const auto timing = previewTouchTimingForFlowSpeed(state.render.touchFlowSpeed);
                sprite.opacity *= touchPreHitAlpha(alphaTouchDelta(state, *queued),
                                                   timing.durationSeconds, timing.showDurationSeconds);
            } else {
                QTransform transform;
                transform.rotate(-visual.angle);
                transform.scale(visual.sizeX, visual.sizeY);
                sprite.center = origin + transform.map(sprite.center - origin);
            }
            auto part = queued ? alphaVisual(state, *queued) : visual;
            if (qRound(rotation / 90) % 2 != 0) std::swap(part.sizeX, part.sizeY);
            applyAlphaVisual(sprite, part);
        }
        layerState.sprites.append(sprite);
    };

    for (int markerIndex = 0; markerIndex < markers.size(); ++markerIndex) {
        const TimelineNoteMarker& marker = markers.markerAt(markerIndex);
        if ((marker.isMine || marker.headMine) && mineHitBy(state, marker, state.playheadSeconds)) continue;
        if (marker.type != QLatin1String("touch")) {
            continue;
        }
        if (qFuzzyIsNull(marker.touchPoint.x()) && qFuzzyIsNull(marker.touchPoint.y())) {
            continue;
        }
        // The JUST frame belongs to the feedback plane, outside the
        // petals' warning window. It follows ALPHA but not COLOR/SIZE/ANGLE.
        const auto& just = state.skin.touchJustImage;
        if (marker.alphaTouchLayout && !just.isNull() && alphaTouchJustVisible(state, marker)) {
            PreviewSpriteDescriptor sprite;
            sprite.image = &just;
            sprite.center = mapLogicalPointToRect(alpha::displayTouchPoint(marker), playfieldRect);
            sprite.width = just.width() * kTouchAssetScale * canvasScale;
            sprite.height = just.height() * kTouchAssetScale * canvasScale;
            sprite.opacity = alphaVisual(state, marker).opacity;
            if (sprite.opacity > 0.) justFrames.append(sprite);
        }
        const qreal deltaSeconds = state.alphaScene ? alphaTouchDelta(state, marker)
            : static_cast<qreal>(state.playheadSeconds - marker.second);
        const PreviewTouchTiming touchTiming = markerTouchTiming(state.alphaScene ? 1. : marker.hsMultiplier);
        if (deltaSeconds <= -touchTiming.durationSeconds || deltaSeconds >= (marker.noiseJudgment ? marker.noiseJudgment->delay : 0.)) {
            continue;
        }

        mine = state.render.useMineSkin && marker.isMine;
        const QImage& basePointImage =
            (state.render.useMineSkin && marker.isMine && !state.skin.touchPointMineImage.isNull())
                ? state.skin.touchPointMineImage
                : (marker.isBreak && !state.skin.touchPointBreakImage.isNull())
                    ? state.skin.touchPointBreakImage
                    : ((marker.isEach && !state.skin.touchPointEachImage.isNull()) ? state.skin.touchPointEachImage : state.skin.touchPointImage);
        const QImage& baseCornerImage =
            (state.render.useMineSkin && marker.isMine && !state.skin.touchCornerMineImage.isNull())
                ? state.skin.touchCornerMineImage
                : (marker.isBreak && !state.skin.touchCornerBreakImage.isNull())
                    ? state.skin.touchCornerBreakImage
                    : ((marker.isEach && !state.skin.touchCornerEachImage.isNull()) ? state.skin.touchCornerEachImage : state.skin.touchCornerImage);
        if (basePointImage.isNull() || baseCornerImage.isNull()) {
            continue;
        }
        const QImage* cornerImage = &baseCornerImage;
        const PreviewAnimatedSpriteEffect cornerEffect = marker.isBreak
            ? PreviewAnimatedSpriteEffect::BreakAnimate
            : PreviewAnimatedSpriteEffect::None;
        const bool cornerImageCacheable = true;

        const QPointF point = mapLogicalPointToRect(alpha::displayTouchPoint(marker), playfieldRect);
        if (state.alphaScene) {
            visual = alphaVisual(state, marker);
            origin = point;
        }
        const qreal alpha =
            touchPreHitAlpha(deltaSeconds, touchTiming.durationSeconds, touchTiming.showDurationSeconds);
        const qreal logicalOffset = touchLogicalOffsetForDelta(
            deltaSeconds,
            kTouchStartOffset,
            kTouchClosedOffset,
            touchTiming.durationSeconds,
            touchTiming.showDurationSeconds,
            touchTiming.closeDurationSeconds
        );
        const qreal offset = mapLogicalLengthToRect(logicalOffset, playfieldRect);
        const QVector<int>& sensorList = sensorMarkers.value(touchRegionKey(marker));
        const bool isFrontOnSensor = !sensorList.isEmpty() && sensorList.first() == markerIndex;

        const qreal pointWidth = qMax<qreal>(1.0, qRound(basePointImage.width() * kTouchAssetScale * canvasScale));
        const qreal pointHeight = qMax<qreal>(1.0, qRound(basePointImage.height() * kTouchAssetScale * canvasScale));
        const qreal cornerWidth = qMax<qreal>(1.0, qRound(cornerImage->width() * kTouchAssetScale * canvasScale));
        qreal cornerHeight = qMax<qreal>(1.0, qRound(cornerImage->height() * kTouchAssetScale * canvasScale));
        // A touch skin replaces each moving petal, leaving the point and
        // the per-sensor queue borders in place.
        if (const auto* custom = alphaImage(state, marker.headImagePath)) {
            cornerImage = custom;
            cornerHeight = cornerWidth * custom->height() / custom->width();
        }

        const struct {
            qreal dx;
            qreal dy;
            int angle;
        } layout[] = {
            {0.0, -offset, kTouchUpAngleDegrees},
            {offset, 0.0, kTouchRightAngleDegrees},
            {0.0, offset, kTouchDownAngleDegrees},
            {-offset, 0.0, kTouchLeftAngleDegrees},
        };
        for (const auto& pieceLayout : layout) {
            appendSprite(
                cornerImage,
                QPointF(point.x() + pieceLayout.dx, point.y() + pieceLayout.dy),
                cornerWidth,
                cornerHeight,
                pieceLayout.angle,
                alpha,
                cornerEffect,
                cornerImageCacheable
            );
        }
        // Per-sensor borders: emitted only on the front marker's iteration so each
        // sensor gets at most one border_2 / border_3 (matches MajdataPlay's per-sensor TouchBorder).
        // Variant follows queue[1] / queue[2]. The legacy border appears
        // instantly. Alpha follows the queued Touch's own visual properties.
        if (isFrontOnSensor && sensorList.size() >= kTouchOverlapBorder2Threshold) {
            const TimelineNoteMarker& secondMarker = markers.markerAt(sensorList.at(1));
            const QImage* secondBorder2 = (state.render.useMineSkin && secondMarker.isMine && !state.skin.touchBorder2MineImage.isNull())
                ? &state.skin.touchBorder2MineImage
                : secondMarker.isBreak
                    ? &state.skin.touchBorder2BreakImage
                    : (secondMarker.isEach
                        ? &state.skin.touchBorder2EachImage
                        : &state.skin.touchBorder2Image);
            if (secondBorder2 != nullptr && !secondBorder2->isNull()) {
                appendSprite(
                    secondBorder2,
                    point,
                    qMax<qreal>(1.0, qRound(secondBorder2->width() * kTouchAssetScale * canvasScale)),
                    qMax<qreal>(1.0, qRound(secondBorder2->height() * kTouchAssetScale * canvasScale)),
                    0.0,
                    1.0, PreviewAnimatedSpriteEffect::None, true, &secondMarker
                );
            }
            if (sensorList.size() >= kTouchOverlapBorder3Threshold) {
                const TimelineNoteMarker& thirdMarker = markers.markerAt(sensorList.at(2));
                const QImage* thirdBorder3 = (state.render.useMineSkin && thirdMarker.isMine && !state.skin.touchBorder3MineImage.isNull())
                    ? &state.skin.touchBorder3MineImage
                    : thirdMarker.isBreak
                        ? &state.skin.touchBorder3BreakImage
                        : (thirdMarker.isEach
                            ? &state.skin.touchBorder3EachImage
                            : &state.skin.touchBorder3Image);
                if (thirdBorder3 != nullptr && !thirdBorder3->isNull()) {
                    appendSprite(
                        thirdBorder3,
                        point,
                        qMax<qreal>(1.0, qRound(thirdBorder3->width() * kTouchAssetScale * canvasScale)),
                        qMax<qreal>(1.0, qRound(thirdBorder3->height() * kTouchAssetScale * canvasScale)),
                        0.0,
                        1.0, PreviewAnimatedSpriteEffect::None, true, &thirdMarker
                    );
                }
            }
        }
        appendSprite(&basePointImage, point, pointWidth, pointHeight, 0.0, alpha);
    }

    if (!justFrames.isEmpty()) layerState.sprites += justFrames;
    return layerState;
}

}  // namespace miacode::preview::scene
