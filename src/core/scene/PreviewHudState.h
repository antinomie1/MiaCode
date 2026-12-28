#pragma once

#include <array>

#include <QFont>
#include <QString>
#include <QStringList>
#include <QVector>

#include "core/chart/model/TimelineData.h"

namespace miacode::preview::scene {

struct PreviewJudgmentCounts {
    int perfect = 0;
    int great = 0;
    int good = 0;
    int miss = 0;
    int late = 0;

    int fast() const { return perfect + great + good - late; }
    int nonCritical() const { return perfect + great + good + miss; }
};

struct PreviewHudStats {
    int tapPlayed = 0;
    int holdPlayed = 0;
    int slidePlayed = 0;
    int touchPlayed = 0;
    int breakPlayed = 0;
    int tapTotal = 0;
    int holdTotal = 0;
    int slideTotal = 0;
    int touchTotal = 0;
    int breakTotal = 0;
    int combo = 0;
    int totalNotes = 0;
    int dxScore = 0;
    int dxScoreMax = 0;
    double finaleRate = 0.0;
    double deluxeRate = 0.0;
    double deluxeBreakCurrent = 0;
    int deluxeBreakTotal = 0;
    PreviewJudgmentCounts judgments;

    int judgedCount() const { return tapPlayed + holdPlayed + slidePlayed + touchPlayed + breakPlayed; }
    int weightPlayed() const { return tapPlayed + 2 * holdPlayed + 3 * slidePlayed + touchPlayed + 5 * breakPlayed; }
    int weightTotal() const { return tapTotal + 2 * holdTotal + 3 * slideTotal + touchTotal + 5 * breakTotal; }
    double remainingRate() const
    {
        const int total = weightTotal();
        return total ? 100. * (total - weightPlayed()) / total : 100.;
    }
    double deluxeDownRate(bool includeUnplayedBreaks) const
    {
        if (!judgments.nonCritical())
            return includeUnplayedBreaks ? 101. : 100. + (deluxeBreakTotal ? deluxeBreakCurrent / deluxeBreakTotal : 0.);
        const double bonus = !includeUnplayedBreaks ? 0.
            : breakTotal ? double(breakTotal - breakPlayed) / breakTotal : 1.;
        return deluxeRate + remainingRate() + bonus;
    }

    // ObjectCounter's side rates and score modes show chart progress.
    // The center achievement and combo use actual judgments instead.
    double finaleProgress() const
    {
        if (!judgments.nonCritical()) return finaleRate;
        return weightTotal() ? 100. * (weightPlayed() + .2 * breakPlayed) / weightTotal() : 0.;
    }
    double deluxeProgress() const
    {
        if (!judgments.nonCritical()) return deluxeRate;
        return (weightTotal() ? 100. * weightPlayed() / weightTotal() : 0.)
            + (breakTotal ? double(breakPlayed) / breakTotal : 0.);
    }
};

enum class PreviewHudFontArea {
    ChartInfo,
    Timestamp,
    CenterDisplay,
    ObjectStats,
    DebugInfo,
};

// Empty paths select the area's bundled font; configuration belongs to a scene/task.
struct PreviewHudFontSettings {
    std::array<QString, 5> paths;
    bool operator==(const PreviewHudFontSettings&) const = default;
    QString path(PreviewHudFontArea area) const { return paths[static_cast<int>(area)]; }
};

struct PreviewHudFontAreaChoice {
    PreviewHudFontArea area;
    const char* labelKey;
    const char* sample;
};

PreviewHudStats computePreviewHudStats(const QVector<TimelineNoteMarker>& noteMarkers, double second);
QString formatPreviewHudTimeLabel(double seconds);
QString previewHudFontFamilyForFile(const QString& path);
QFont previewHudDefaultFontForArea(
    PreviewHudFontArea area,
    int pointSize,
    QFont::Weight weight = QFont::Medium);
QFont previewHudTimestampFontForArea(
    const PreviewHudFontSettings& settings,
    PreviewHudFontArea area,
    int pointSize,
    QFont::Weight weight = QFont::Medium);
QFont previewHudMonoFontForArea(
    const PreviewHudFontSettings& settings,
    PreviewHudFontArea area,
    int pointSize,
    QFont::Weight weight = QFont::Medium);
QVector<PreviewHudFontAreaChoice> previewHudFontAreaChoices();
int previewHudFontAreaId(PreviewHudFontArea area);
PreviewHudFontArea previewHudFontAreaFromId(int areaId);
int previewHudFontAreaIndex(PreviewHudFontArea area);

}  // namespace miacode::preview::scene
