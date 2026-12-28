#pragma once

#include "core/chart/alpha/AlphaNoiseInput.h"

#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

// Pad entry time along a slide or wifi track, as a proportion of the track.
struct MuriPadTimeEntry {
    QString pad;
    double proportion = 0.0;
};

struct TimelineBeatMarker {
    double second = 0.0;
    bool major = false;
    int sourceLine = 1;
    int sourceCol = 1;
};

struct TimelineNoteMarker {
    double second = 0.0;
    double endSecond = -1.0;
    double slideTraceSecond = -1.0;
    double availableSecond = -1.0;
    int parseOrder = -1;
    int stream = 0;
    int eachGroupId = -1;
    int sourceLine = 1;
    int sourceCol = 1;
    int lane = 1;
    int endLane = 1;
    QString type;
    QString slideDisplayKey;
    QString slideTrackKey;
    QStringList slideSegmentKeys;
    QVector<double> slideSegmentShootSeconds;
    QVector<double> slideSegmentDurations;
    QVector<QVector<MuriPadTimeEntry>> slideSegmentPadEnterTimes;
    QVector<double> slideSegmentCriticalProportions;
    QVector<QVector<QPointF>> slideSegmentPoints;
    QVector<QVector<double>> slideSegmentAngles;
    QVector<QVector<QPointF>> wifiLanePoints;
    QVector<QVector<double>> wifiLaneAngles;
    QVector<QVector<QVector<QPointF>>> slideTrackAreaPoints;
    QVector<QVector<QVector<double>>> slideTrackAreaRotations;
    QVector<QVector<double>> slideTrackAreaThresholds;
    QVector<QVector<QVector<double>>> slideTrackAreaCheckpoints;
    QVector<QVector<QVector<int>>> slideTrackAreaCutIndices;
    QVector<QVector<QPointF>> wifiTrackAreaPoints;
    QVector<QVector<double>> wifiTrackAreaRotations;
    QVector<QVector<int>> wifiTrackAreaImageIndices;
    QVector<double> wifiTrackAreaThresholds;
    QVector<QVector<double>> wifiTrackAreaCheckpoints;
    QVector<MuriPadTimeEntry> wifiPadEnterTimes;
    double wifiCriticalProportion = 1.0;
    double slideNativeTrackLength = 0.0;
    double slideRuntimeTrackLength = 0.0;
    QPointF touchPoint;
    QString touchPad;
    // A slide's head and track can be made display-only independently.
    QString headImagePath;
    QString trackImagePath;
    bool borrowedPath = false;
    double carrierHoldSeconds = 0;
    double touchRadius = -1;
    bool dZone = false;
    QVector<QVector<QStringList>> slideJudgeSequences;
    bool fakeHead = false;
    bool fakeTrack = false;
    bool tapUsesStarMaterial = false;
    bool tapStarDouble = false;
    bool isEach = false;
    // Alpha commands use the struck heads in this stream before simultaneous
    // streams are merged into a visual Each. A yellow slide trail is separate.
    bool eachInStream = false;
    bool touchSlide = false;
    bool alphaTouchLayout = false;
    bool isBreak = false;
    bool isEx = false;
    bool isFirework = false;
    // A mine requires no automatic press, but an accidental contact can miss.
    // `isMine` covers
    // tap/hold/touch/touch_hold; slides use trackMine below.
    bool isMine = false;
    bool onSlide = false;
    bool slideHead = false;
    bool tailOnSlideHead = false;
    bool slideEach = false;
    bool sameHeadSlide = false;
    bool beforeSlide = false;
    bool afterSlide = false;
    bool headEach = false;
    bool headBreak = false;
    bool headEx = false;
    bool slideHeadUsesTapMaterial = false;
    bool trackBreak = false;
    // Slide mine components are independent: `8m-4` sets `headMine`, while
    // `8-4m[...]` sets `trackMine`; both modifiers may be present together.
    bool trackMine = false;
    bool headMine = false;
    bool hasHeadStar = true;
    bool headlessImmediate = false;
    // HS (hi-speed) multiplier in effect at the moment this note was emitted.
    // Frozen at emission — subsequent <HS*N> directives only affect notes
    // emitted after, so hold bodies retain their start-time HS even if a
    // later directive crosses the body. Effective fall speed = userFlowSpeed
    // * hsMultiplier. Default 1.0 = current/legacy behavior.
    double hsMultiplier = 1.0;

    // Only notes overlapping a positive X interval allocate an input result.
    std::shared_ptr<const miacode::alpha::NoiseJudgment> noiseJudgment;
};

namespace miacode::alpha {

// MajdataCore.MineJudgment: key heads clear after the perfect window,
// while a touch mine clears immediately after the authored moment.
inline constexpr double mineKeyWindowSeconds = 0.05;
inline constexpr double mineTouchEarlySeconds = 0.15;

inline double keyJudgeSecond(const TimelineNoteMarker& marker)
{
    if (marker.noiseJudgment) return marker.second + marker.noiseJudgment->delay;
    return marker.second + (marker.headMine || (marker.isMine && marker.type == u"tap") ? mineKeyWindowSeconds : 0.0);
}

inline double headDisplayEnd(const TimelineNoteMarker& marker)
{
    if (marker.noiseJudgment) return keyJudgeSecond(marker);
    // FakeNoteLifetime includes the exact 150 ms frame. Allow for
    // round-off when an export subtracts its lead-in from the frame time.
    return marker.second + (marker.fakeHead ? .15 + 1e-7 : 0.);
}

inline double holdJudgeSecond(const TimelineNoteMarker& marker)
{
    const double head = marker.noiseJudgment ? keyJudgeSecond(marker) : marker.second;
    return qMax(head, marker.endSecond);
}

inline bool noiseMiss(const TimelineNoteMarker& marker)
{
    return marker.noiseJudgment && marker.noiseJudgment->grade == NoiseGrade::Miss;
}

inline bool holdInputBlocked(const TimelineNoteMarker& marker, double time)
{
    return marker.noiseJudgment && activeNoise(marker.noiseJudgment->gaps, time - marker.second);
}

}  // namespace miacode::alpha
