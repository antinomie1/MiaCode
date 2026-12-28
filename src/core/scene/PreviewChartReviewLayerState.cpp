#include "core/chart/alpha/AlphaInheritance.h"
#include "core/scene/PreviewChartReviewLayerState.h"

#include "core/scene/AlphaDisplayState.h"
#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewOpacityCurves.h"

#include <QSet>
#include <cmath>

namespace {

bool hasAnyChartReviewJudgeAssets(const miacode::preview::scene::PreviewJudgeOverlayAssets& assets)
{
    return !assets.simpleText.normal.image.isNull()
        || !assets.simpleText.breakText.image.isNull()
        || !assets.neutral.straightLeftImage.isNull()
        || !assets.neutral.straightRightImage.isNull()
        || !assets.neutral.circleLeftImage.isNull()
        || !assets.neutral.circleRightImage.isNull()
        || !assets.neutral.wifiUpImage.isNull()
        || !assets.neutral.wifiDownImage.isNull();
}

}  // namespace

namespace miacode::preview::scene {

PreviewChartReviewPreparedEvents buildPreviewChartReviewPreparedEvents(
    const QVector<TimelineNoteMarker>& noteMarkers,
    bool showSlideJudgeOverlay,
    bool showTapJudgeOverlay,
    bool showBreakJudgeOverlay,
    bool showTouchJudgeOverlay,
    PreviewTapJudgeTextDistance tapJudgeTextDistance,
    const PreviewFrameState* frame
)
{
    PreviewChartReviewPreparedEvents events;
    if ((!showSlideJudgeOverlay && !showTapJudgeOverlay && !showBreakJudgeOverlay && !showTouchJudgeOverlay)
        || noteMarkers.isEmpty()) {
        return events;
    }

    events.reserve(noteMarkers.size() * 2);

    const auto placeRingJudge = [&](const TimelineNoteMarker& marker, int lane, PreviewJudgeOverlayPlacement* placement) {
        const auto radius = frame && frame->alphaScene ? alphaDestroyDistance(*frame, marker) : kLogicalDistanceEdge;
        return buildJudgeOverlayRingPlacement(lane, marker.dZone, radius, tapJudgeTextDistance, placement);
    };

    const auto placeTouchJudge = [&](const TimelineNoteMarker& marker, PreviewJudgeOverlayPlacement* placement) {
        if (!buildJudgeOverlaySimplePlacement(marker.touchPad, tapJudgeTextDistance, placement)) return false;
        if (marker.alphaTouchLayout) {
            // TouchDrop.PlayJudgeEffect places the text 0.46 world units
            // inward, or 0.6 units below C, on the visual feedback plane.
            const QPointF center(kLogicalCanvasCenter, kLogicalCanvasCenter);
            const auto radial = alpha::displayTouchPoint(marker) - center;
            const double radius = std::hypot(radial.x(), radial.y());
            if (marker.touchPad == u"C") placement->logicalCenter = center + QPointF(0, 30);
            else placement->logicalCenter = center + (radius > 23 ? radial * (1 - 23 / radius) : QPointF());
        }
        return true;
    };

    QSet<QString> emittedHeadEvents;
    emittedHeadEvents.reserve(noteMarkers.size());

    for (const TimelineNoteMarker& marker : noteMarkers) {
        const auto appendReview = [&](PreviewChartReviewPreparedEvent& event, bool star = false) {
            if (frame && !frame->playbackMineContacts().isEmpty()
                && (marker.isMine || marker.headMine || marker.trackMine)) {
                const auto& misses = frame->playbackMineContacts();
                const auto key = star ? slideHeadEventKey(marker) : makeMarkerAnalysisKey(marker);
                if (const auto hit = misses.constFind(key); hit != misses.cend()) {
                    event.second = *hit;
                    event.miss = true;
                }
            }
            if (marker.noiseJudgment && (event.kind == PreviewChartReviewPreparedKind::SimpleNormal
                || event.kind == PreviewChartReviewPreparedKind::SimpleTouch
                || event.kind == PreviewChartReviewPreparedKind::SimpleBreak)) {
                event.grade = marker.noiseJudgment->grade;
                event.miss = alpha::noiseMiss(marker);
            }
            events.append(event);
        };
        if (marker.fakeHead && marker.type != u"slide" && marker.type != u"wifi") continue;
        if (marker.type == QLatin1String("tap")) {
            if ((marker.isBreak && !showBreakJudgeOverlay)
                || (!marker.isBreak && !showTapJudgeOverlay)) {
                continue;
            }
            PreviewChartReviewPreparedEvent event;
            event.kind = marker.isBreak
                ? PreviewChartReviewPreparedKind::SimpleBreak
                : PreviewChartReviewPreparedKind::SimpleNormal;
            event.second = alpha::keyJudgeSecond(marker);
            if (placeRingJudge(marker, marker.lane, &event.placement)) {
                appendReview(event);
            }
            continue;
        }
        if (marker.type == QLatin1String("hold")) {
            if (marker.endSecond < 0.0
                || (marker.isBreak && !showBreakJudgeOverlay)
                || (!marker.isBreak && !showTapJudgeOverlay)) {
                continue;
            }
            PreviewChartReviewPreparedEvent event;
            event.kind = marker.isBreak
                ? PreviewChartReviewPreparedKind::SimpleBreak
                : PreviewChartReviewPreparedKind::SimpleNormal;
            event.second = alpha::holdJudgeSecond(marker);
            const int lane = (marker.endLane >= 1 && marker.endLane <= 8) ? marker.endLane : marker.lane;
            if (placeRingJudge(marker, lane, &event.placement)) {
                appendReview(event);
            }
            continue;
        }
        if (marker.type == QLatin1String("touch")) {
            if (marker.touchPad.isEmpty()
                || (marker.isBreak && !showBreakJudgeOverlay)
                || (!marker.isBreak && !showTouchJudgeOverlay)) {
                continue;
            }
            PreviewChartReviewPreparedEvent event;
            event.kind = marker.isBreak
                ? PreviewChartReviewPreparedKind::SimpleBreak
                : PreviewChartReviewPreparedKind::SimpleTouch;
            event.second = alpha::keyJudgeSecond(marker);
            if (placeTouchJudge(marker, &event.placement)) {
                appendReview(event);
            }
            continue;
        }
        if (marker.type == QLatin1String("touch_hold")) {
            if (marker.endSecond < 0.0
                || marker.touchPad.isEmpty()
                || (marker.isBreak && !showBreakJudgeOverlay)
                || (!marker.isBreak && !showTouchJudgeOverlay)) {
                continue;
            }
            PreviewChartReviewPreparedEvent event;
            event.kind = marker.isBreak
                ? PreviewChartReviewPreparedKind::SimpleBreak
                : PreviewChartReviewPreparedKind::SimpleTouch;
            event.second = alpha::holdJudgeSecond(marker);
            if (placeTouchJudge(marker, &event.placement)) {
                appendReview(event);
            }
            continue;
        }
        if (marker.type != QLatin1String("slide") && marker.type != QLatin1String("wifi")) {
            continue;
        }

        if (marker.hasHeadStar && !marker.fakeHead) {
            const bool showHeadJudgeOverlay = marker.headBreak ? showBreakJudgeOverlay : showTapJudgeOverlay;
            const QString helperKey = slideHeadEventKey(marker);
            if (showHeadJudgeOverlay && !emittedHeadEvents.contains(helperKey)) {
                emittedHeadEvents.insert(helperKey);
                PreviewChartReviewPreparedEvent headEvent;
                headEvent.kind = marker.headBreak
                    ? PreviewChartReviewPreparedKind::SimpleBreak
                    : PreviewChartReviewPreparedKind::SimpleNormal;
                headEvent.second = alpha::keyJudgeSecond(marker);
                if (placeRingJudge(marker, marker.lane, &headEvent.placement)) {
                    appendReview(headEvent, true);
                }
            }
        }
        if (marker.fakeTrack || !showSlideJudgeOverlay) {
            continue;
        }

        PreviewChartReviewPreparedEvent event;
        event.second = chartReviewSlideJudgeSecond(marker);
        const int lane = qBound(1, marker.endLane, 8);
        if (marker.type == QLatin1String("wifi")) {
            event.kind =
                (lane == 1 || lane == 2 || lane == 7 || lane == 8)
                ? PreviewChartReviewPreparedKind::WifiUp
                : PreviewChartReviewPreparedKind::WifiDown;
            event.placement = buildJudgeOverlayWifiPlacement(
                lane, event.kind == PreviewChartReviewPreparedKind::WifiUp, marker.dZone);
            appendReview(event);
            continue;
        }

        const QString segmentKey = !marker.slideSegmentKeys.isEmpty()
            ? marker.slideSegmentKeys.constLast()
            : marker.slideTrackKey;
        bool appendEvent = true;
        if (slideKeyUsesCcwJudgeSprite(segmentKey)) {
            event.kind = PreviewChartReviewPreparedKind::CircleLeft;
            event.placement = buildJudgeOverlayCircleCcwPlacement(lane);
        } else if (slideKeyUsesCwJudgeSprite(segmentKey)) {
            event.kind = PreviewChartReviewPreparedKind::CircleRight;
            event.placement = buildJudgeOverlayCircleCwPlacement(lane);
        } else {
            bool useRightImage = false;
            appendEvent = buildJudgeOverlayStraightPlacement(marker, &event.placement, &useRightImage);
            event.kind = useRightImage
                ? PreviewChartReviewPreparedKind::StraightRight
                : PreviewChartReviewPreparedKind::StraightLeft;
        }

        if (appendEvent) {
            appendReview(event);
        }
    }

    return events;
}

PreviewSpriteDescriptors buildPreviewChartReviewLayerSprites(
    const PreviewFrameState& state,
    const QRectF& playfieldRect,
    const PreviewChartReviewPreparedEvents* preparedEvents,
    SlideJudgeRenderGroup group
)
{
    PreviewSpriteDescriptors sprites;
    const bool showSlideJudgeOverlay = state.muriRenderOptions.showChartReviewSlideJudgeOverlay;
    const bool showTapJudgeOverlay = state.muriRenderOptions.showChartReviewTapJudgeOverlay;
    const bool showBreakJudgeOverlay = state.muriRenderOptions.showChartReviewBreakJudgeOverlay;
    const bool showTouchJudgeOverlay = state.muriRenderOptions.showChartReviewTouchJudgeOverlay;
    if (state.muriRenderOptions.renderMode == RenderMode::MaimuriDxStyle
        || (!showSlideJudgeOverlay && !showTapJudgeOverlay && !showBreakJudgeOverlay && !showTouchJudgeOverlay)
        || !hasAnyChartReviewJudgeAssets(state.judgeOverlay)) {
        return sprites;
    }

    const PreviewChartReviewPreparedEvents ownedPreparedEvents =
        preparedEvents != nullptr
        ? PreviewChartReviewPreparedEvents()
        : buildPreviewChartReviewPreparedEvents(
              state.noteMarkers,
              showSlideJudgeOverlay,
              showTapJudgeOverlay,
              showBreakJudgeOverlay,
              showTouchJudgeOverlay,
              state.render.tapJudgeTextDistance,
              &state);
    const PreviewChartReviewPreparedEvents& events =
        preparedEvents != nullptr ? *preparedEvents : ownedPreparedEvents;

    sprites.reserve(events.size());
    for (const PreviewChartReviewPreparedEvent& event : events) {
        const bool isJudgeText =
            event.kind == PreviewChartReviewPreparedKind::SimpleNormal
            || event.kind == PreviewChartReviewPreparedKind::SimpleTouch
            || event.kind == PreviewChartReviewPreparedKind::SimpleBreak;
        if ((group == SlideJudgeRenderGroup::JudgeTextOnly && !isJudgeText)
            || (group == SlideJudgeRenderGroup::SlideShapeOnly && isJudgeText)) {
            continue;
        }

        const qreal elapsedSeconds = static_cast<qreal>(state.playheadSeconds - event.second);
        if (elapsedSeconds < 0.0 || elapsedSeconds > kMaimuriDxJudgeMaxLifetimeSeconds) {
            continue;
        }

        const QImage* image = nullptr;
        QRectF sourceRect;
        qreal alpha = 0.0;
        qreal simpleScale = 1.0;

        const auto& slideArt = event.miss ? state.judgeOverlay.miss : state.judgeOverlay.neutral;
        switch (event.kind) {
        case PreviewChartReviewPreparedKind::SimpleNormal:
        case PreviewChartReviewPreparedKind::SimpleTouch:
        case PreviewChartReviewPreparedKind::SimpleBreak: {
            const bool isBreak = !event.miss && event.grade == alpha::NoiseGrade::Critical
                && event.kind == PreviewChartReviewPreparedKind::SimpleBreak;
            image = isBreak
                ? &state.judgeOverlay.simpleText.breakText.image
                : &state.judgeOverlay.simpleText.normal.image;
            sourceRect = isBreak
                ? state.judgeOverlay.simpleText.breakText.sourceRect
                : state.judgeOverlay.simpleText.normal.sourceRect;
            if (image->isNull()) {
                image = isBreak
                    ? &state.judgeOverlay.simpleText.normal.image
                    : &state.judgeOverlay.simpleText.breakText.image;
                sourceRect = isBreak
                    ? state.judgeOverlay.simpleText.normal.sourceRect
                    : state.judgeOverlay.simpleText.breakText.sourceRect;
            }
            const auto& text = state.judgeOverlay.simpleText;
            const auto* alternate = event.miss ? &text.miss
                : event.grade == alpha::NoiseGrade::Good ? &text.good
                : event.grade == alpha::NoiseGrade::Great ? &text.great
                : event.grade == alpha::NoiseGrade::Perfect ? &text.perfect : nullptr;
            if (alternate) {
                image = &alternate->image;
                sourceRect = alternate->sourceRect;
            }
            alpha = maimuriDxSimpleJudgeAlpha(
                elapsedSeconds,
                kMaimuriDxJudgeLifetimeSeconds,
                kMaimuriDxSimpleJudgeFadeInSeconds,
                isBreak ? kMaimuriDxBreakJudgeFadeOutStartSeconds : kMaimuriDxJudgeFadeOutStartSeconds,
                kMaimuriDxSimpleJudgeFadeOutEndSeconds
            );
            simpleScale = maimuriDxSimpleJudgeScale(
                elapsedSeconds,
                kMaimuriDxSimpleJudgeScalePopStartScale,
                kMaimuriDxSimpleJudgeScalePopEndScale,
                kMaimuriDxSimpleJudgeScalePopEndSeconds
            );
            if (isBreak) {
                alpha *= maimuriDxSimpleJudgeBreakFlash(
                    elapsedSeconds,
                    kMaimuriDxSimpleJudgeBreakFlashPeriodSeconds,
                    kMaimuriDxSimpleJudgeBreakFlashEndSeconds,
                    kMaimuriDxSimpleJudgeBreakFlashFloor
                );
            }
            break;
        }
        case PreviewChartReviewPreparedKind::StraightLeft:
            image = &slideArt.straightLeftImage;
            alpha = maimuriDxSlideJudgeAlpha(
                elapsedSeconds,
                kMaimuriDxSlideJudgeLifetimeSeconds,
                kMaimuriDxSlideJudgeFadeInEndSeconds,
                kMaimuriDxSlideJudgeFadeOutStartSeconds,
                kMaimuriDxSlideJudgeFadeOutEndSeconds
            );
            break;
        case PreviewChartReviewPreparedKind::StraightRight:
            image = &slideArt.straightRightImage;
            alpha = maimuriDxSlideJudgeAlpha(
                elapsedSeconds,
                kMaimuriDxSlideJudgeLifetimeSeconds,
                kMaimuriDxSlideJudgeFadeInEndSeconds,
                kMaimuriDxSlideJudgeFadeOutStartSeconds,
                kMaimuriDxSlideJudgeFadeOutEndSeconds
            );
            break;
        case PreviewChartReviewPreparedKind::CircleLeft:
            image = &slideArt.circleLeftImage;
            alpha = maimuriDxSlideJudgeAlpha(
                elapsedSeconds,
                kMaimuriDxSlideJudgeLifetimeSeconds,
                kMaimuriDxSlideJudgeFadeInEndSeconds,
                kMaimuriDxSlideJudgeFadeOutStartSeconds,
                kMaimuriDxSlideJudgeFadeOutEndSeconds
            );
            break;
        case PreviewChartReviewPreparedKind::CircleRight:
            image = &slideArt.circleRightImage;
            alpha = maimuriDxSlideJudgeAlpha(
                elapsedSeconds,
                kMaimuriDxSlideJudgeLifetimeSeconds,
                kMaimuriDxSlideJudgeFadeInEndSeconds,
                kMaimuriDxSlideJudgeFadeOutStartSeconds,
                kMaimuriDxSlideJudgeFadeOutEndSeconds
            );
            break;
        case PreviewChartReviewPreparedKind::WifiUp:
            image = &slideArt.wifiUpImage;
            alpha = maimuriDxSlideJudgeAlpha(
                elapsedSeconds,
                kMaimuriDxSlideJudgeLifetimeSeconds,
                kMaimuriDxSlideJudgeFadeInEndSeconds,
                kMaimuriDxSlideJudgeFadeOutStartSeconds,
                kMaimuriDxSlideJudgeFadeOutEndSeconds
            );
            break;
        case PreviewChartReviewPreparedKind::WifiDown:
            image = &slideArt.wifiDownImage;
            alpha = maimuriDxSlideJudgeAlpha(
                elapsedSeconds,
                kMaimuriDxSlideJudgeLifetimeSeconds,
                kMaimuriDxSlideJudgeFadeInEndSeconds,
                kMaimuriDxSlideJudgeFadeOutStartSeconds,
                kMaimuriDxSlideJudgeFadeOutEndSeconds
            );
            break;
        }

        if (state.alphaDisplay) {
            const auto& display = *state.alphaDisplay;
            alpha *= !isJudgeText ? display.slideJudgeOpacity
                : event.kind == PreviewChartReviewPreparedKind::SimpleTouch ? display.touchJudgeOpacity
                : event.kind == PreviewChartReviewPreparedKind::SimpleBreak ? display.breakJudgeOpacity
                : display.tapJudgeOpacity;
        }
        const PreviewSpriteDescriptor sprite =
            buildJudgeOverlaySpriteDescriptor(image, sourceRect, event.placement, alpha, playfieldRect, simpleScale);
        if (sprite.image != nullptr) {
            sprites.append(sprite);
        }
    }

    return sprites;
}

}  // namespace miacode::preview::scene
