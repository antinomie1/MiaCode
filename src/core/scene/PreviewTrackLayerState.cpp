#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewTrackLayerState.h"
#include "core/scene/PreviewJudgeOverlayShared.h"

#include "core/scene/PreviewAnimatedSpriteHelpers.h"
#include "core/scene/PreviewMarkerDrawOrder.h"
#include "core/scene/PreviewOpacityCurves.h"
#include "core/scene/PreviewSceneConstants.h"
#include "core/scene/PreviewSceneMath.h"
#include "core/scene/PreviewSkinSelectors.h"
#include "core/scene/PreviewTrackShared.h"
#include "core/scene/PreviewTrackShrink.h"

#include <QHash>
#include <QVarLengthArray>

#include <algorithm>
#include <cmath>
#include <optional>

namespace {

using MarkerMuriStateLookup = QHash<QString, const MarkerMuriState*>;

QString markerAnalysisBaseKey(const TimelineNoteMarker& marker)
{
    return QStringLiteral("%1|%2|%3|%4|%5|%6|%7")
        .arg(marker.type)
        .arg(marker.second, 0, 'f', 6)
        .arg(marker.lane)
        .arg(marker.endLane)
        .arg(marker.sourceLine)
        .arg(marker.sourceCol)
        .arg(marker.slideTrackKey);
}

QString markerAnalysisBaseKeyFromStateKey(const QString& key)
{
    int separatorCount = 0;
    for (int index = 0; index < key.size(); ++index) {
        if (key.at(index) != QLatin1Char('|')) {
            continue;
        }
        separatorCount += 1;
        if (separatorCount == 7) {
            return key.left(index);
        }
    }
    return key;
}

const MarkerMuriState* findMarkerMuriState(
    const QHash<QString, MarkerMuriState>& states,
    MarkerMuriStateLookup& slideFallbackStateByBaseKey,
    bool& fallbackReady,
    const TimelineNoteMarker& marker
)
{
    if (states.isEmpty()) return nullptr;
    const QString exactKey = makeMarkerAnalysisKey(marker);
    if (const auto it = states.constFind(exactKey); it != states.constEnd()) {
        return &it.value();
    }

    if (marker.type == QLatin1String("slide") || marker.type == QLatin1String("wifi")) {
        if (!fallbackReady) {
            fallbackReady = true;
            for (auto it = states.constBegin(); it != states.constEnd(); ++it) {
                if (it.value().markerType != QLatin1String("slide") && it.value().markerType != QLatin1String("wifi")) continue;
                const QString key = markerAnalysisBaseKeyFromStateKey(it.key());
                if (!slideFallbackStateByBaseKey.contains(key)) slideFallbackStateByBaseKey.insert(key, &it.value());
            }
        }
        const QString baseKey = markerAnalysisBaseKey(marker);
        if (const auto it = slideFallbackStateByBaseKey.constFind(baseKey); it != slideFallbackStateByBaseKey.constEnd()) {
            return it.value();
        }
    }
    return nullptr;
}

}  // namespace

namespace miacode::preview::scene {

PreviewTrackLayerState buildPreviewTrackLayerState(
    const PreviewFrameState& state,
    const PreviewActiveMarkerView& markers,
    const QRectF& playfieldRect
)
{
    PreviewTrackLayerState layerState;
    layerState.sprites.reserve(markers.size() * 32);

    const bool usesPreparedDrawOrder = markers.usesPreparedLayer() && !markers.preparedDrawOrder().isEmpty();
    QVector<int> orderedPreparedIndices;
    QVector<int> orderedMarkerViewIndices;
    if (usesPreparedDrawOrder) {
        orderedPreparedIndices = markers.activePreparedIndices();
        std::stable_sort(orderedPreparedIndices.begin(), orderedPreparedIndices.end(), [&markers](int a, int b) {
            return markers.preparedDrawRank(a) < markers.preparedDrawRank(b);
        });
    } else {
        orderedMarkerViewIndices.reserve(markers.size());
        for (int markerViewIndex = 0; markerViewIndex < markers.size(); ++markerViewIndex) {
            const TimelineNoteMarker& marker = markers.markerAt(markerViewIndex);
            if (marker.type == QLatin1String("slide") || marker.type == QLatin1String("wifi")) {
                orderedMarkerViewIndices.append(markerViewIndex);
            }
        }
        sortPreviewMarkerViewIndicesForDraw(
            markers,
            &orderedMarkerViewIndices,
            state.render.slideEarlierSecondAndTextOnTop
        );
    }

    // Preview Mode: Erase by Area selects the area-stepped clear; otherwise the
    // build's default trim mode applies.
    const PreviewSlideTrackTrimMode trimMode =
        state.muriRenderOptions.renderMode == RenderMode::EraseByArea
        ? PreviewSlideTrackTrimMode::EraseByArea
        : kPreviewSlideTrackTrimMode;

    const bool animate = state.render.slideShrinkAnimation && trimMode != PreviewSlideTrackTrimMode::AreaImmediate;
    const double tail = animate ? miacode::preview_gameplay::kSlideShrinkDurationSeconds : 0.;
    std::optional<PreviewTrackShrink> shrink;
    const qreal canvasScale = playfieldRect.width() / kLogicalCanvasSize;
    MarkerMuriStateLookup slideFallbackStateByBaseKey;
    bool fallbackReady = false;
    const auto markerMuriState = [&](const TimelineNoteMarker& marker) -> const MarkerMuriState* {
        if (state.muriRenderOptions.renderMode != RenderMode::MaimuriDxStyle) return nullptr;
        return findMarkerMuriState(state.muriAnalysisReport.markerStates,
                                  slideFallbackStateByBaseKey, fallbackReady, marker);
    };

    AlphaVisual visual;
    const QImage* custom = nullptr;
    const auto appendSprite = [&layerState, &playfieldRect, canvasScale, &state, &visual, &custom](
                                  const QImage* image,
                                  const QPointF& logicalPoint,
                                  qreal rotationDegrees,
                                  qreal opacity,
                                  PreviewAnimatedSpriteEffect effect,
                                  bool cacheable,
                                  double scale,
                                  bool wifi
                              ) {
        if (image == nullptr || image->isNull() || opacity <= 0.0 || scale <= 0.0) {
            return;
        }
        PreviewSpriteDescriptor sprite;
        sprite.image = custom ? custom : image;
        sprite.center = mapLogicalPointToRect(
            QPointF(kLogicalCanvasCenter + logicalPoint.x(), kLogicalCanvasCenter + logicalPoint.y()),
            playfieldRect
        );
        sprite.width = qMax<qreal>(1.0, qRound(image->width() * canvasScale * kSlideTrackScale));
        sprite.height = custom ? sprite.width * custom->height() / custom->width()
            : qMax<qreal>(1.0, qRound(image->height() * canvasScale * kSlideTrackScale));
        sprite.rotationDegrees = rotationDegrees;
        sprite.opacity = opacity;
        sprite.effect = effect;
        sprite.cacheable = cacheable;
        if (state.alphaScene) applyAlphaVisual(sprite, visual);
        // SlideBase.Shrink: compress across the arrow's local direction.
        // Angled Wi-Fi rows shrink to their centers on both axes.
        if (scale < 1.) {
            sprite.height *= scale;
            if (wifi) sprite.width *= scale;
            sprite.opacity *= std::sqrt(scale);
        }
        layerState.sprites.append(sprite);
    };

    // MajdataPlay's slide bar only switches to the break (flash) material once its fade-in
    // completes at FadeInCompletedTiming (== Timing - fullBright); while fading in it uses the
    // plain material. Mirror that: gate BreakAnimate on the full-bright point so the track does
    // not shimmer during fade-in. (The moving star keeps its own break flash in another layer.)
    const auto breakFlashEffect = [&](const TimelineNoteMarker& m) -> PreviewAnimatedSpriteEffect {
        if (m.trackMine && state.render.useMineSkin) return PreviewAnimatedSpriteEffect::MineGray;
        if (!m.trackBreak) {
            return PreviewAnimatedSpriteEffect::None;
        }
        const qreal brightStartSecond =
            static_cast<qreal>(m.second) - alphaTrackTiming(state, m).fullBrightLeadInSeconds;
        return state.playheadSeconds >= brightStartSecond
            ? PreviewAnimatedSpriteEffect::BreakAnimate
            : PreviewAnimatedSpriteEffect::None;
    };

    const auto appendSlideArea = [&](const TimelineNoteMarker& marker,
                                     int segmentIndex,
                                     int areaIndex,
                                     int localCut,
                                     const QImage* image,
                                     qreal opacity,
                                     PreviewAnimatedSpriteEffect effect,
                                     bool trimFromTail,
                                     bool cacheable) {
        if (image == nullptr || image->isNull() || opacity <= 0.0) {
            return;
        }
        if (segmentIndex < 0 || segmentIndex >= marker.slideTrackAreaPoints.size()) {
            return;
        }

        const QVector<QVector<QPointF>>& segmentAreas = marker.slideTrackAreaPoints[segmentIndex];
        if (areaIndex < 0 || areaIndex >= segmentAreas.size()) {
            return;
        }
        const QVector<QPointF>& points = segmentAreas[areaIndex];
        if (points.isEmpty()) {
            return;
        }
        const QVector<double>& rotations = marker.slideTrackAreaRotations.value(segmentIndex).value(areaIndex);
        const int clampedCut = qBound(0, localCut, points.size());
        if (clampedCut >= points.size()) {
            return;
        }

        const int startPointIndex = trimFromTail ? 0 : clampedCut;
        const int endPointIndex = trimFromTail ? points.size() - clampedCut : points.size();
        const int first = shrink ? shrink->takeArea(points.size()) : 0;
        for (int pointIndex = startPointIndex; pointIndex < endPointIndex; ++pointIndex) {
            const int ordinal = first + (trimFromTail ? int(points.size()) - 1 - pointIndex : pointIndex);
            appendSprite(image, points[pointIndex], -rotations.value(pointIndex), opacity, effect, cacheable,
                         shrink ? shrink->scale(ordinal) : 1., false);
        }
    };

    const auto appendWifiArea = [&](const TimelineNoteMarker& marker,
                                    int areaIndex,
                                    int localCut,
                                    qreal opacity,
                                    bool wholeArea = false) {
        if (areaIndex < 0 || areaIndex >= marker.wifiTrackAreaPoints.size() || opacity <= 0.0) {
            return;
        }
        const QVector<QPointF>& points = marker.wifiTrackAreaPoints[areaIndex];
        if (points.isEmpty()) {
            return;
        }
        const QVector<double>& rotations = marker.wifiTrackAreaRotations.value(areaIndex);
        const QVector<int>& imageIndices = marker.wifiTrackAreaImageIndices.value(areaIndex);
        const int clampedCut = qBound(0, localCut, points.size());
        if (clampedCut >= points.size()) {
            return;
        }

        const PreviewAnimatedSpriteEffect effect = breakFlashEffect(marker);
        const int first = shrink && !wholeArea ? shrink->takeArea(points.size()) : 0;
        for (int pointIndex = clampedCut; pointIndex < points.size(); ++pointIndex) {
            const int imageIndex = imageIndices.value(pointIndex, pointIndex);
            const QImage* baseImage = selectWifiTrackImage(
                state.skin, marker, imageIndex, 0, state.render.useMineSkin);
            if (baseImage == nullptr || baseImage->isNull()) {
                continue;
            }

            const int ordinal = wholeArea ? areaIndex : first + pointIndex;
            appendSprite(baseImage, points[pointIndex], -rotations.value(pointIndex), opacity, effect, true,
                         shrink ? shrink->scale(ordinal) : 1., true);
        }
    };

    const int orderedCount = usesPreparedDrawOrder ? orderedPreparedIndices.size() : orderedMarkerViewIndices.size();
    for (int orderIndex = 0; orderIndex < orderedCount; ++orderIndex) {
        const int preparedIndex = usesPreparedDrawOrder ? orderedPreparedIndices.at(orderIndex) : -1;
        const int markerViewIndex = usesPreparedDrawOrder ? -1 : orderedMarkerViewIndices.at(orderIndex);
        const TimelineNoteMarker& marker = usesPreparedDrawOrder
            ? markers.markerForPreparedIndex(preparedIndex)
            : markers.markerAt(markerViewIndex);
        if (marker.trackMine && mineHitBy(state, marker, state.playheadSeconds, true)) continue;
        const double slideSecond = alphaSlideSecond(state, marker);
        if (animate) shrink.emplace(state, marker, slideSecond);
        custom = alphaImage(state, marker.trackImagePath);
        if (state.alphaScene) visual = alphaVisual(state, marker, alpha::Target::Slide);
        if (marker.type == QLatin1String("slide")) {
            if (!state.muriRenderOptions.showSlideTracks) {
                continue;
            }
            const PreviewSlideTrackTiming trackTiming = alphaTrackTiming(state, marker);
            // A track can start before chart time zero. Its geometry and
            // visibility window determine whether it can be rendered.
            if (marker.slideTrackAreaPoints.isEmpty()
                || slideSecond < marker.second - trackTiming.appearLeadInSeconds
                || (marker.endSecond > marker.slideTraceSecond && state.playheadSeconds >= marker.endSecond + tail)) {
                continue;
            }

            const QImage* baseImage = selectSlideTrackImage(state.skin, marker, state.render.useMineSkin);
            if (baseImage == nullptr || baseImage->isNull()) {
                continue;
            }
            const PreviewAnimatedSpriteEffect effect = breakFlashEffect(marker);
            const QImage* renderImage = baseImage;
            const bool cacheable = true;

            if (state.muriRenderOptions.renderMode == RenderMode::MaimuriDxStyle) {
                const MarkerMuriState* muriState = markerMuriState(marker);
                if (muriState != nullptr && !muriState->slideSegments.isEmpty()) {
                    qreal opacity = 1.0;
                    if (marker.fakeTrack || slideSecond < marker.slideTraceSecond) {
                        opacity = alphaTrackOpacity(state, marker, trackTiming);
                        if (opacity < 0.0) {
                            continue;
                        }
                    }

                    const auto appendDxSlideRuntimeAreas = [&](qreal areaOpacity) {
                        if (areaOpacity <= 0.0) {
                            return;
                        }

                        for (int segmentIndex = marker.slideTrackAreaPoints.size() - 1; segmentIndex >= 0; --segmentIndex) {
                            const QVector<QVector<QPointF>>& areas = marker.slideTrackAreaPoints[segmentIndex];
                            const MuriSegmentState& segmentState = muriState->slideSegments.value(segmentIndex);
                            for (int areaIndex = areas.size() - 1; areaIndex >= 0; --areaIndex) {
                                const QVector<MuriCheckpointState>& checkpoints = segmentState.areaCheckpoints.value(areaIndex);
                                const int count = areas[areaIndex].size();
                                const auto hiddenAt = [&](double second) {
                                    if (checkpoints.isEmpty()) {
                                        return segmentState.completedSecond >= 0.0
                                            && second >= segmentState.completedSecond - 1e-6 ? count : 0;
                                    }
                                    const int passed = passedCheckpointCount(checkpoints, second);
                                    if (passed >= checkpoints.size()) return count;
                                    return slideAreaCutForPassedCount(
                                        marker.slideTrackAreaCutIndices.value(segmentIndex).value(areaIndex),
                                        passed, count);
                                };
                                const int localCut = shrink ? shrink->trim(count, hiddenAt) : hiddenAt(slideSecond);
                                if (localCut >= count) continue;
                                appendSlideArea(
                                    marker,
                                    segmentIndex,
                                    areaIndex,
                                    localCut,
                                    renderImage,
                                    areaOpacity,
                                    effect,
                                    false,
                                    cacheable
                                );
                            }
                        }
                    };

                    appendDxSlideRuntimeAreas(opacity);

                    const qreal flashOpacity = muriFlashOpacity(muriState->flashSecond, slideSecond);
                    if (flashOpacity > 0.0) {
                        appendDxSlideRuntimeAreas(flashOpacity);
                    }
                    continue;
                }
            }

            int startSegment = 0;
            int startAreaIndex = 0;
            int partialTrimCount = 0;
            int removedArrowCount = 0;
            qreal startProportion = 0.0;
            qreal opacity = 1.0;
            if (marker.fakeTrack || slideSecond < marker.slideTraceSecond) {
                opacity = alphaTrackOpacity(state, marker, trackTiming);
                if (opacity < 0.0) {
                    continue;
                }
            }
            if (slideSecond >= marker.slideTraceSecond && !marker.fakeTrack
                       && trimMode == PreviewSlideTrackTrimMode::AreaImmediate
                       && !marker.slideSegmentShootSeconds.isEmpty()
                       && marker.slideSegmentShootSeconds.size() == marker.slideSegmentDurations.size()
                       && marker.slideTrackAreaPoints.size() == marker.slideSegmentDurations.size()) {
                for (int i = marker.slideSegmentShootSeconds.size() - 1; i >= 0; --i) {
                    if (slideSecond >= marker.slideSegmentShootSeconds[i]) {
                        startSegment = i;
                        break;
                    }
                }
                startSegment = qBound(0, startSegment, marker.slideTrackAreaPoints.size() - 1);
                const qreal duration = qMax<qreal>(0.001, marker.slideSegmentDurations.value(startSegment));
                startProportion = qBound<qreal>(
                    0.0,
                    static_cast<qreal>((slideSecond - marker.slideSegmentShootSeconds[startSegment]) / duration),
                    1.0
                );
                const int areaCount = marker.slideTrackAreaPoints[startSegment].size();
                startAreaIndex = currentAreaIndexForProportion(
                    marker.slideTrackAreaThresholds.value(startSegment),
                    startProportion,
                    areaCount
                );
                if (startAreaIndex >= 0 && startAreaIndex < areaCount) {
                    partialTrimCount = slideAreaTrimCountForProportion(
                        marker.slideTrackAreaPoints[startSegment][startAreaIndex],
                        marker.slideTrackAreaThresholds.value(startSegment),
                        marker.slideTrackAreaCheckpoints.value(startSegment).value(startAreaIndex),
                        marker.slideTrackAreaCutIndices.value(startSegment).value(startAreaIndex),
                        startAreaIndex,
                        startProportion
                    );
                }
            } else if (slideSecond >= marker.slideTraceSecond && (!marker.fakeTrack || shrink)) {
                const bool stepped = trimMode == PreviewSlideTrackTrimMode::EraseByArea;
                const auto erase = stepped ? buildPreviewSlideEraseByAreaData(marker) : PreviewSlideEraseByAreaData{};
                const bool generated = !marker.slideJudgeSequences.isEmpty();
                QVarLengthArray<int, 8> offsets;
                if (generated && !stepped) {
                    offsets.append(0);
                    for (const auto& segment : marker.slideTrackAreaPoints) {
                        int total = offsets.back();
                        for (const auto& area : segment) total += area.size();
                        offsets.append(total);
                    }
                }
                const int count = stepped ? erase.totalArrowCount
                    : generated ? offsets.back() : totalSlideTrackArrowCount(marker.slideTrackAreaPoints);
                const auto hiddenAt = [&](double second) -> int {
                    if (second < marker.slideTraceSecond || marker.fakeTrack) return 0;
                    if (stepped || generated) {
                        int segment = 0;
                        qreal progress = 0;
                        previewSlideStarSegment(marker, second, marker.slideTrackAreaPoints.size(), &segment, &progress);
                        if (stepped) return previewSlideEraseByAreaHiddenArrowCount(erase, segment, progress);
                        // Generated bars are head first. They clear half a pitch ahead of the star.
                        const int bars = offsets.at(segment + 1) - offsets.at(segment);
                        return offsets.at(segment) + qMin(bars, qFloor(progress * (bars + 1) + .5));
                    }
                    if (state.alphaScene) {
                        if (const auto hidden = alphaHiddenArrows(state, marker, second)) return *hidden;
                    }
                    const double duration = qMax(.001, marker.endSecond - marker.slideTraceSecond);
                    const double progress = qBound(0., (second - marker.slideTraceSecond) / duration, 1.);
                    return qBound(0, qFloor(progress * count), count);
                };
                removedArrowCount = shrink ? shrink->trim(count, hiddenAt, !stepped && !generated)
                                           : hiddenAt(slideSecond);
            }

            if (trimMode == PreviewSlideTrackTrimMode::AreaImmediate) {
                for (int segmentIndex = marker.slideTrackAreaPoints.size() - 1; segmentIndex > startSegment; --segmentIndex) {
                    const QVector<QVector<QPointF>>& areas = marker.slideTrackAreaPoints[segmentIndex];
                    for (int areaIndex = areas.size() - 1; areaIndex >= 0; --areaIndex) {
                        appendSlideArea(
                            marker,
                            segmentIndex,
                            areaIndex,
                            0,
                            renderImage,
                            opacity,
                            effect,
                            false,
                            cacheable
                        );
                    }
                }
                if (startSegment >= 0 && startSegment < marker.slideTrackAreaPoints.size()) {
                    const QVector<QVector<QPointF>>& areas = marker.slideTrackAreaPoints[startSegment];
                    const int clampedStartArea = qBound(0, startAreaIndex, areas.size());
                    if (clampedStartArea >= 0 && clampedStartArea < areas.size()) {
                        partialTrimCount = slideAreaTrimCountForProportion(
                            areas[clampedStartArea],
                            marker.slideTrackAreaThresholds.value(startSegment),
                            marker.slideTrackAreaCheckpoints.value(startSegment).value(clampedStartArea),
                            marker.slideTrackAreaCutIndices.value(startSegment).value(clampedStartArea),
                            clampedStartArea,
                            startProportion
                        );
                    }
                    for (int areaIndex = areas.size() - 1; areaIndex >= clampedStartArea; --areaIndex) {
                        const int localCut = areaIndex == clampedStartArea ? partialTrimCount : 0;
                        appendSlideArea(
                            marker,
                            startSegment,
                            areaIndex,
                            localCut,
                            renderImage,
                            opacity,
                            effect,
                            false,
                            cacheable
                        );
                    }
                }
            } else {
                const auto trimStart = findPreviewSlideTrackTrimStart(
                    marker.slideTrackAreaPoints, removedArrowCount);
                const int trimSegment = trimStart.segmentIndex;
                const int trimArea = trimStart.areaIndex;
                const int trimLocalCut = trimStart.localCut;

                for (int segmentIndex = marker.slideTrackAreaPoints.size() - 1; segmentIndex > trimSegment; --segmentIndex) {
                    const QVector<QVector<QPointF>>& areas = marker.slideTrackAreaPoints[segmentIndex];
                    for (int areaIndex = areas.size() - 1; areaIndex >= 0; --areaIndex) {
                        appendSlideArea(
                            marker,
                            segmentIndex,
                            areaIndex,
                            0,
                            renderImage,
                            opacity,
                            effect,
                            marker.slideJudgeSequences.isEmpty(),
                            cacheable
                        );
                    }
                }
                if (trimSegment >= 0 && trimSegment < marker.slideTrackAreaPoints.size()) {
                    const QVector<QVector<QPointF>>& areas = marker.slideTrackAreaPoints[trimSegment];
                    for (int areaIndex = areas.size() - 1; areaIndex >= trimArea; --areaIndex) {
                        const int localCut = areaIndex == trimArea ? trimLocalCut : 0;
                        appendSlideArea(
                            marker,
                            trimSegment,
                            areaIndex,
                            localCut,
                            renderImage,
                            opacity,
                            effect,
                            marker.slideJudgeSequences.isEmpty(),
                            cacheable
                        );
                    }
                }
            }
            continue;
        }

        if (marker.type != QLatin1String("wifi")) {
            continue;
        }
        if (!state.muriRenderOptions.showSlideTracks) {
            continue;
        }
        const PreviewSlideTrackTiming trackTiming = alphaTrackTiming(state, marker);
        if (marker.wifiTrackAreaPoints.isEmpty()
            || slideSecond < marker.second - trackTiming.appearLeadInSeconds
            || (marker.endSecond > marker.slideTraceSecond && state.playheadSeconds >= marker.endSecond + tail)) {
            continue;
        }

        qreal opacity = 1.0;
        int startAreaIndex = 0;
        qreal startProportion = 0.0;
        int removedArrowCount = 0;
        const MarkerMuriState* muriState = markerMuriState(marker);
        if (marker.fakeTrack || slideSecond < marker.slideTraceSecond) {
            opacity = alphaTrackOpacity(state, marker, trackTiming);
            if (opacity < 0.0) {
                continue;
            }
        }

        if (state.muriRenderOptions.renderMode == RenderMode::MaimuriDxStyle
            && muriState != nullptr
            && (!muriState->wifiLaneProgressSeconds.isEmpty() || !muriState->wifiLaneAreas.isEmpty())) {
            const int totalAreaCount = marker.wifiTrackAreaPoints.size();
            const auto hiddenAreasAt = [&](double second) {
                int startRuntimeAreaIndex = totalAreaCount;
                const int laneCount = qMax(muriState->wifiLaneProgressSeconds.size(), muriState->wifiLaneAreas.size());
                for (int laneIndex = 0; laneIndex < laneCount; ++laneIndex) {
                    startRuntimeAreaIndex = qMin(
                        startRuntimeAreaIndex,
                        qBound(
                            0,
                            currentWifiLaneAreaIndexAt(
                                muriState->wifiLaneProgressSeconds.value(laneIndex),
                                muriState->wifiLaneAreas.value(laneIndex),
                                second
                            ),
                            totalAreaCount
                        )
                    );
                }
                const bool padCPassed = !state.muriRenderOptions.wifiNeedC
                    || (muriState->wifiPadCSecond >= 0.0 && second >= muriState->wifiPadCSecond - 1e-6);
                if (padCPassed
                    && muriState->wifiCompletedSecond >= 0.0
                    && second >= muriState->wifiCompletedSecond - 1e-6) {
                    startRuntimeAreaIndex = totalAreaCount;
                }
                if (!padCPassed && totalAreaCount > 0) {
                    startRuntimeAreaIndex = qMin(startRuntimeAreaIndex, totalAreaCount - 1);
                }
                return startRuntimeAreaIndex;
            };
            const int first = shrink ? shrink->trim(totalAreaCount, hiddenAreasAt) : hiddenAreasAt(slideSecond);
            for (int areaIndex = totalAreaCount - 1; areaIndex >= first; --areaIndex)
                appendWifiArea(marker, areaIndex, 0, opacity, true);
            continue;
        }

        if (slideSecond >= marker.slideTraceSecond && (!marker.fakeTrack || shrink)) {
            const double duration = qMax(.001, marker.endSecond - marker.slideTraceSecond);
            const auto progress = [&](double second) {
                return qBound(0., (second - marker.slideTraceSecond) / duration, 1.);
            };
            if (trimMode == PreviewSlideTrackTrimMode::AreaImmediate) {
                startProportion = progress(slideSecond);
                startAreaIndex = currentAreaIndexForProportion(
                    marker.wifiTrackAreaThresholds, startProportion, marker.wifiTrackAreaPoints.size());
            } else {
                const int count = totalWifiTrackArrowCount(marker.wifiTrackAreaPoints);
                QVector<int> areaRowCounts;
                if (trimMode == PreviewSlideTrackTrimMode::EraseByArea) {
                    areaRowCounts.reserve(marker.wifiTrackAreaPoints.size());
                    for (const auto& rows : marker.wifiTrackAreaPoints) areaRowCounts.append(rows.size());
                }
                const auto hiddenAt = [&](double second) -> int {
                    if (second < marker.slideTraceSecond || marker.fakeTrack) return 0;
                    if (!areaRowCounts.isEmpty())
                        return previewWifiEraseByAreaHiddenRowCount(
                            areaRowCounts, marker.wifiCriticalProportion, progress(second));
                    if (state.alphaScene) {
                        if (const auto hidden = alphaHiddenArrows(state, marker, second)) return *hidden;
                    }
                    return qBound(0, qFloor(progress(second) * count), count);
                };
                removedArrowCount = shrink ? shrink->trim(count, hiddenAt, areaRowCounts.isEmpty())
                                           : hiddenAt(slideSecond);
            }
        }

        const int clampedStartArea = qBound(0, startAreaIndex, marker.wifiTrackAreaPoints.size());
        int partialTrimCount = 0;
        if (trimMode == PreviewSlideTrackTrimMode::AreaImmediate
            && clampedStartArea >= 0
            && clampedStartArea < marker.wifiTrackAreaPoints.size()) {
            const QVector<double>& areaCheckpoints = marker.wifiTrackAreaCheckpoints.value(clampedStartArea);
            if (!areaCheckpoints.isEmpty()) {
                int passed = 0;
                for (double checkpoint : areaCheckpoints) {
                    if (startProportion >= checkpoint) {
                        ++passed;
                    } else {
                        break;
                    }
                }
                partialTrimCount = qBound(
                    0,
                    qFloor(
                        static_cast<qreal>(passed) * marker.wifiTrackAreaPoints[clampedStartArea].size()
                        / areaCheckpoints.size()
                    ),
                    marker.wifiTrackAreaPoints[clampedStartArea].size()
                );
            }
        }

        if (trimMode == PreviewSlideTrackTrimMode::AreaImmediate) {
            for (int areaIndex = marker.wifiTrackAreaPoints.size() - 1; areaIndex >= clampedStartArea; --areaIndex) {
                const int localCut = areaIndex == clampedStartArea ? partialTrimCount : 0;
                appendWifiArea(marker, areaIndex, localCut, opacity);
            }
        } else {
            int trimArea = marker.wifiTrackAreaPoints.size();
            int trimLocalCut = 0;
            int remainingToRemove = removedArrowCount;
            for (int areaIndex = 0; areaIndex < marker.wifiTrackAreaPoints.size(); ++areaIndex) {
                const int areaArrowCount = marker.wifiTrackAreaPoints[areaIndex].size();
                if (remainingToRemove < areaArrowCount) {
                    trimArea = areaIndex;
                    trimLocalCut = qBound(0, remainingToRemove, areaArrowCount);
                    remainingToRemove = 0;
                    break;
                }
                remainingToRemove -= areaArrowCount;
            }
            for (int areaIndex = marker.wifiTrackAreaPoints.size() - 1; areaIndex >= trimArea; --areaIndex) {
                const int localCut = areaIndex == trimArea ? trimLocalCut : 0;
                appendWifiArea(marker, areaIndex, localCut, opacity);
            }
        }
    }

    return layerState;
}

}  // namespace miacode::preview::scene
