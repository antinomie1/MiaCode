#pragma once

#include "core/chart/alpha/AlphaNotes.h"
#include "core/scene/PreviewOpacityCurves.h"

#include <QColor>
#include <QImage>
#include <memory>
#include <optional>

namespace miacode::preview::scene {

struct PreviewFrameState;
struct PreviewSpriteDescriptor;
class AlphaScene;

// HoldDrop's sliced rectangle always adds 1.4 playfield units to
// the distance between the two endpoints, regardless of the file aspect.
inline constexpr double kAlphaHoldEndsHeight = 1.4 * 50.;

struct AlphaVisual {
    QColor color;
    double sizeX = 1, sizeY = 1, opacity = 1, angle = 0;
};

std::shared_ptr<const AlphaScene> prepareAlphaScene(const PreviewFrameState& state);
const QImage* alphaImage(const PreviewFrameState& state, const QString& path);
const QVector<int>& alphaCarrierIndices(const PreviewFrameState& state);
double alphaHoldLength(const PreviewFrameState& state, const TimelineNoteMarker& marker);
std::optional<int> alphaHiddenArrows(const PreviewFrameState& state, const TimelineNoteMarker& marker,
                                     double slideSecond);
bool alphaSlideBackward(const PreviewFrameState& state, const TimelineNoteMarker& marker);
double alphaAppearance(const PreviewFrameState& state, const TimelineNoteMarker& marker);
double alphaBounceLead(const PreviewFrameState& state, const TimelineNoteMarker& marker);
double alphaVisibleStart(const PreviewFrameState& state, const TimelineNoteMarker& marker);
double alphaDestroyDistance(const PreviewFrameState& state, const TimelineNoteMarker& marker);
TapApproachSample alphaRing(const PreviewFrameState& state, const TimelineNoteMarker& marker, bool tail = false);
double alphaTouchWarningProgress(const PreviewFrameState& state, const TimelineNoteMarker& marker);
double alphaTouchHoldElapsed(const PreviewFrameState& state, const TimelineNoteMarker& marker);
double alphaTouchDelta(const PreviewFrameState& state, const TimelineNoteMarker& marker);
bool alphaTouchJustVisible(const PreviewFrameState& state, const TimelineNoteMarker& marker);
PreviewSlideTrackTiming alphaTrackTiming(const PreviewFrameState& state, const TimelineNoteMarker& marker);
double alphaTrackOpacity(const PreviewFrameState& state, const TimelineNoteMarker& marker,
                         const PreviewSlideTrackTiming& timing);
double alphaSlideSecond(const PreviewFrameState& state, const TimelineNoteMarker& marker);
double alphaSlideSecondAt(const PreviewFrameState& state, const TimelineNoteMarker& marker, double second);
QVector<double> alphaSlideTimeBoundaries(const PreviewFrameState& state, const TimelineNoteMarker& marker,
                                         double from, double to);
AlphaVisual alphaVisual(const PreviewFrameState& state, const TimelineNoteMarker& marker,
                        alpha::Target component = alpha::Target::Global);
void applyAlphaVisual(PreviewSpriteDescriptor& sprite, const AlphaVisual& visual);

}  // namespace miacode::preview::scene
