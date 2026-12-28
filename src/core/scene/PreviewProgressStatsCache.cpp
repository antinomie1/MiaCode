#include "core/scene/PreviewProgressStatsCache.h"

#include "core/analysis/MuriTypes.h"
#include "core/scene/PreviewFireworkWarmupPolicy.h"

#include <QHash>

#include <algorithm>

namespace {

enum class StatsCategory {
    Tap,
    Hold,
    Slide,
    Touch,
    Break,
};

QString slideHeadEventKey(const TimelineNoteMarker& marker)
{
    return QStringLiteral("slide_head_star|%1|%2|%3|%4|%5")
        .arg(marker.second, 0, 'f', 6)
        .arg(marker.lane)
        .arg(marker.sourceLine)
        .arg(marker.sourceCol)
        .arg(marker.eachGroupId);
}

double slideJudgeSecondFor(const TimelineNoteMarker& marker)
{
    if (marker.endSecond > marker.second) {
        return marker.endSecond;
    }
    if (marker.slideTraceSecond > marker.second) {
        return marker.slideTraceSecond;
    }
    return marker.second;
}

struct ObjectEventDelta {
    double judgeSecond = 0.0;
    StatsCategory category = StatsCategory::Tap;
};

using miacode::alpha::NoiseGrade;

struct HudEventDelta {
    double judgeSecond = 0.0;
    StatsCategory category = StatsCategory::Tap;
    double finaleCurrentDelta = 0.0;
    double deluxeBaseCurrentDelta = 0.0;
    int deluxeBreakCurrentDelta = 0;
    NoiseGrade grade = NoiseGrade::Critical;
    bool late = false;
};

template <typename PrefixT>
qsizetype lastPrefixIndexAt(const QVector<PrefixT>& prefixes, double second)
{
    if (prefixes.isEmpty()) {
        return -1;
    }

    qsizetype left = 0;
    qsizetype right = prefixes.size();
    const double target = second + 1e-6;
    while (left < right) {
        const qsizetype middle = left + (right - left) / 2;
        if (prefixes[middle].judgeSecond <= target) {
            left = middle + 1;
        } else {
            right = middle;
        }
    }
    return left - 1;
}

void incrementObjectTotal(
    miacode::preview::scene::PreviewObjectStatsSnapshot* totals,
    StatsCategory category
)
{
    Q_ASSERT(totals != nullptr);

    switch (category) {
    case StatsCategory::Tap:
        ++totals->tapTotal;
        break;
    case StatsCategory::Hold:
        ++totals->holdTotal;
        break;
    case StatsCategory::Slide:
        ++totals->slideTotal;
        break;
    case StatsCategory::Touch:
        ++totals->touchTotal;
        break;
    case StatsCategory::Break:
        ++totals->breakTotal;
        break;
    }
    ++totals->totalCount;
}

void applyObjectPlayedDelta(
    miacode::preview::scene::PreviewObjectStatsSnapshot* snapshot,
    StatsCategory category
)
{
    Q_ASSERT(snapshot != nullptr);

    switch (category) {
    case StatsCategory::Tap:
        ++snapshot->tapPlayed;
        break;
    case StatsCategory::Hold:
        ++snapshot->holdPlayed;
        break;
    case StatsCategory::Slide:
        ++snapshot->slidePlayed;
        break;
    case StatsCategory::Touch:
        ++snapshot->touchPlayed;
        break;
    case StatsCategory::Break:
        ++snapshot->breakPlayed;
        break;
    }
    ++snapshot->totalPlayed;
}

void applyHudPlayedDelta(
    miacode::preview::scene::PreviewHudStats* stats,
    StatsCategory category
)
{
    Q_ASSERT(stats != nullptr);

    switch (category) {
    case StatsCategory::Tap:
        ++stats->tapPlayed;
        break;
    case StatsCategory::Hold:
        ++stats->holdPlayed;
        break;
    case StatsCategory::Slide:
        ++stats->slidePlayed;
        break;
    case StatsCategory::Touch:
        ++stats->touchPlayed;
        break;
    case StatsCategory::Break:
        ++stats->breakPlayed;
        break;
    }
}

}  // namespace

namespace miacode::preview::scene {

void PreviewProgressStatsCache::rebuild(
    const QVector<TimelineNoteMarker>& markers, const QHash<QString, double>& mineMisses)
{
    totals_ = PreviewObjectStatsSnapshot();
    objectEventPrefixes_.clear();
    hudEventPrefixes_.clear();
    judgmentPrefixes_.clear();
    finaleBaseTotal_ = 0.0;
    deluxeBaseTotal_ = 0.0;
    deluxeBreakTotal_ = 0;

    QVector<ObjectEventDelta> objectEvents;
    QVector<HudEventDelta> hudEvents;
    objectEvents.reserve(markers.size() * 2);
    hudEvents.reserve(markers.size() * 2);

    QHash<QString, bool> objectHelperHeadSeen;
    objectHelperHeadSeen.reserve(markers.size());
    QHash<QString, bool> hudHelperHeadSeen;
    hudHelperHeadSeen.reserve(markers.size());

    double miss = -1.0;
    const alpha::NoiseJudgment* input = nullptr;
    const auto addObjectEvent = [this, &objectEvents, &miss](double judgeSecond, StatsCategory category) {
        incrementObjectTotal(&totals_, category);
        objectEvents.append(ObjectEventDelta{miss >= 0.0 ? miss : judgeSecond, category});
    };

    const auto addHudNormalEvent = [this, &hudEvents, &miss, &input](
                                        double judgeSecond,
                                        StatsCategory category,
                                        int finaleScore,
                                        int deluxeValue
                                    ) {
        finaleBaseTotal_ += static_cast<double>(finaleScore);
        deluxeBaseTotal_ += static_cast<double>(deluxeValue);
        hudEvents.append(HudEventDelta{
            miss >= 0.0 ? miss : judgeSecond,
            category,
            static_cast<double>(finaleScore),
            static_cast<double>(deluxeValue),
            0,
            miss >= 0.0 ? NoiseGrade::Miss : input ? input->grade : NoiseGrade::Critical,
            input && input->missedHead
        });
    };

    const auto addHudBreakEvent = [this, &hudEvents, &miss, &input](double judgeSecond) {
        finaleBaseTotal_ += 2500.0;
        deluxeBaseTotal_ += 5.0;
        ++deluxeBreakTotal_;
        hudEvents.append(HudEventDelta{
            miss >= 0.0 ? miss : judgeSecond,
            StatsCategory::Break,
            2600.0,
            5.0,
            1,
            miss >= 0.0 ? NoiseGrade::Miss : input ? input->grade : NoiseGrade::Critical,
            input && input->missedHead
        });
    };

    for (const TimelineNoteMarker& marker : markers) {
        if (isFireworkWarmupMarker(marker)) continue;
        input = marker.noiseJudgment.get();
        if (!mineMisses.isEmpty()) {
            miss = marker.isMine ? mineMisses.value(makeMarkerAnalysisKey(marker), -1.0)
                : marker.headMine ? mineMisses.value(slideHeadEventKey(marker), -1.0) : -1.0;
        }
        if (marker.fakeHead && marker.type != u"slide" && marker.type != u"wifi") continue;
        const QString type = marker.type.toLower();
        if (type == QLatin1String("tap")) {
            if (marker.isBreak) {
                addObjectEvent(alpha::keyJudgeSecond(marker), StatsCategory::Break);
                addHudBreakEvent(alpha::keyJudgeSecond(marker));
            } else {
                addObjectEvent(alpha::keyJudgeSecond(marker), StatsCategory::Tap);
                addHudNormalEvent(alpha::keyJudgeSecond(marker), StatsCategory::Tap, 500, 1);
            }
            continue;
        }

        if (type == QLatin1String("touch")) {
            if (marker.isBreak) {
                addObjectEvent(alpha::keyJudgeSecond(marker), StatsCategory::Break);
                addHudBreakEvent(alpha::keyJudgeSecond(marker));
            } else {
                addObjectEvent(alpha::keyJudgeSecond(marker), StatsCategory::Touch);
                addHudNormalEvent(alpha::keyJudgeSecond(marker), StatsCategory::Touch, 500, 1);
            }
            continue;
        }

        if (type == QLatin1String("hold") || type == QLatin1String("touch_hold")) {
            const double judgeSecond = alpha::holdJudgeSecond(marker);
            if (marker.isBreak) {
                addObjectEvent(judgeSecond, StatsCategory::Break);
                addHudBreakEvent(judgeSecond);
            } else {
                addObjectEvent(judgeSecond, StatsCategory::Hold);
                addHudNormalEvent(
                    judgeSecond,
                    StatsCategory::Hold,
                    1000,
                    2
                );
            }
            continue;
        }

        if (type != QLatin1String("slide") && type != QLatin1String("wifi")) {
            continue;
        }

        if (marker.hasHeadStar && !marker.fakeHead) {
            const QString key = slideHeadEventKey(marker);
            if (!objectHelperHeadSeen.contains(key)) {
                objectHelperHeadSeen.insert(key, true);
                addObjectEvent(alpha::keyJudgeSecond(marker), marker.headBreak ? StatsCategory::Break : StatsCategory::Tap);
            }
            if (!hudHelperHeadSeen.contains(key)) {
                hudHelperHeadSeen.insert(key, true);
                if (marker.headBreak) {
                    addHudBreakEvent(alpha::keyJudgeSecond(marker));
                } else {
                    addHudNormalEvent(alpha::keyJudgeSecond(marker), StatsCategory::Tap, 500, 1);
                }
            }
        }

        if (marker.fakeTrack) continue;
        input = nullptr;  // The star and track have independent judgments.
        if (!mineMisses.isEmpty()) miss = marker.trackMine ? mineMisses.value(makeMarkerAnalysisKey(marker), -1.0) : -1.0;
        const double judgeSecond = slideJudgeSecondFor(marker);
        if (marker.trackBreak) {
            addObjectEvent(judgeSecond, StatsCategory::Break);
            addHudBreakEvent(judgeSecond);
        } else {
            addObjectEvent(judgeSecond, StatsCategory::Slide);
            addHudNormalEvent(judgeSecond, StatsCategory::Slide, 1500, 3);
        }
    }

    auto sortByJudgeSecond = [](const auto& a, const auto& b) {
        if (!qFuzzyCompare(a.judgeSecond + 1.0, b.judgeSecond + 1.0)) {
            return a.judgeSecond < b.judgeSecond;
        }
        return false;
    };
    std::stable_sort(objectEvents.begin(), objectEvents.end(), sortByJudgeSecond);
    std::stable_sort(hudEvents.begin(), hudEvents.end(), sortByJudgeSecond);

    objectEventPrefixes_.reserve(objectEvents.size());
    PreviewObjectStatsSnapshot objectRunning;
    for (const ObjectEventDelta& event : objectEvents) {
        applyObjectPlayedDelta(&objectRunning, event.category);
        objectEventPrefixes_.append(ObjectEventPrefix{
            event.judgeSecond,
            objectRunning.tapPlayed,
            objectRunning.holdPlayed,
            objectRunning.slidePlayed,
            objectRunning.touchPlayed,
            objectRunning.breakPlayed,
            objectRunning.totalPlayed
        });
    }

    hudEventPrefixes_.reserve(hudEvents.size());
    PreviewHudStats hudRunning;
    double finaleCurrent = 0.0;
    double deluxeBaseCurrent = 0.0;
    double deluxeBreakCurrent = 0;
    PreviewJudgmentCounts counts;
    int combo = 0;
    int successful = 0;
    for (const HudEventDelta& event : hudEvents) {
        applyHudPlayedDelta(&hudRunning, event.category);
        if (event.grade == NoiseGrade::Miss) {
            combo = 0;
        } else {
            ++combo;
            ++successful;
        }
        if (event.grade == NoiseGrade::Critical) {
            finaleCurrent += event.finaleCurrentDelta;
            deluxeBaseCurrent += event.deluxeBaseCurrentDelta;
            deluxeBreakCurrent += event.deluxeBreakCurrentDelta;
        } else {
            // HoldDrop can downgrade a successful head to FastPerfect1,
            // FastGreat or FastGood, or recover a missed head as LateGood.
            const bool isBreak = event.category == StatsCategory::Break;
            if (event.grade == NoiseGrade::Miss) {
                ++counts.miss;
            } else if (event.grade == NoiseGrade::Perfect) {
                ++counts.perfect;
                finaleCurrent += isBreak ? 2550. : event.finaleCurrentDelta;
                deluxeBaseCurrent += event.deluxeBaseCurrentDelta;
                if (isBreak) deluxeBreakCurrent += .75;
            } else if (event.grade == NoiseGrade::Great) {
                ++counts.great;
                finaleCurrent += isBreak ? 2000. : event.finaleCurrentDelta * .8;
                deluxeBaseCurrent += event.deluxeBaseCurrentDelta * .8;
                if (isBreak) deluxeBreakCurrent += .4;
            } else {
                ++counts.good;
                if (event.late) ++counts.late;
                finaleCurrent += isBreak ? 1000. : event.finaleCurrentDelta * .5;
                deluxeBaseCurrent += isBreak ? 2. : event.deluxeBaseCurrentDelta * .5;
                if (isBreak) deluxeBreakCurrent += .3;
            }
            judgmentPrefixes_.append({event.judgeSecond, counts});
        }
        hudEventPrefixes_.append(HudEventPrefix{
            event.judgeSecond,
            hudRunning.tapPlayed,
            hudRunning.holdPlayed,
            hudRunning.slidePlayed,
            hudRunning.touchPlayed,
            hudRunning.breakPlayed,
            finaleCurrent,
            deluxeBaseCurrent,
            deluxeBreakCurrent,
            combo,
            successful
        });
    }
}

bool PreviewProgressStatsCache::isEmpty() const
{
    return totals_.totalCount <= 0
        && objectEventPrefixes_.isEmpty()
        && hudEventPrefixes_.isEmpty()
        && qFuzzyIsNull(finaleBaseTotal_)
        && qFuzzyIsNull(deluxeBaseTotal_)
        && deluxeBreakTotal_ <= 0;
}

PreviewObjectStatsSnapshot PreviewProgressStatsCache::snapshotAt(double second) const
{
    PreviewObjectStatsSnapshot snapshot = totals_;
    const qsizetype index = lastPrefixIndexAt(objectEventPrefixes_, second);
    if (index < 0) {
        snapshot.tapPlayed = 0;
        snapshot.holdPlayed = 0;
        snapshot.slidePlayed = 0;
        snapshot.touchPlayed = 0;
        snapshot.breakPlayed = 0;
        snapshot.totalPlayed = 0;
        return snapshot;
    }

    const ObjectEventPrefix& prefix = objectEventPrefixes_.at(index);
    snapshot.tapPlayed = prefix.tapPlayed;
    snapshot.holdPlayed = prefix.holdPlayed;
    snapshot.slidePlayed = prefix.slidePlayed;
    snapshot.touchPlayed = prefix.touchPlayed;
    snapshot.breakPlayed = prefix.breakPlayed;
    snapshot.totalPlayed = prefix.totalPlayed;
    return snapshot;
}

PreviewHudStats PreviewProgressStatsCache::hudStatsAt(double second) const
{
    PreviewHudStats stats;
    stats.tapTotal = totals_.tapTotal;
    stats.holdTotal = totals_.holdTotal;
    stats.slideTotal = totals_.slideTotal;
    stats.touchTotal = totals_.touchTotal;
    stats.breakTotal = totals_.breakTotal;
    stats.totalNotes = totals_.totalCount;
    stats.dxScoreMax = totals_.totalCount * 3;
    stats.deluxeBreakTotal = deluxeBreakTotal_;
    const qsizetype index = lastPrefixIndexAt(hudEventPrefixes_, second);
    if (index < 0) {
        return stats;
    }

    const HudEventPrefix& prefix = hudEventPrefixes_.at(index);
    stats.tapPlayed = prefix.tapPlayed;
    stats.holdPlayed = prefix.holdPlayed;
    stats.slidePlayed = prefix.slidePlayed;
    stats.touchPlayed = prefix.touchPlayed;
    stats.breakPlayed = prefix.breakPlayed;
    stats.tapTotal = totals_.tapTotal;
    stats.holdTotal = totals_.holdTotal;
    stats.slideTotal = totals_.slideTotal;
    stats.touchTotal = totals_.touchTotal;
    stats.breakTotal = totals_.breakTotal;
    stats.combo = prefix.combo;
    stats.totalNotes = totals_.totalCount;
    if (!judgmentPrefixes_.isEmpty()) {
        const auto gradeIndex = lastPrefixIndexAt(judgmentPrefixes_, second);
        if (gradeIndex >= 0) stats.judgments = judgmentPrefixes_.at(gradeIndex).counts;
    }
    stats.dxScore = prefix.successful * 3
        - stats.judgments.perfect - 2 * stats.judgments.great - 3 * stats.judgments.good;
    stats.dxScoreMax = totals_.totalCount * 3;
    stats.finaleRate = finaleBaseTotal_ > 0.0
        ? (prefix.finaleCurrent / finaleBaseTotal_) * 100.0
        : 0.0;
    stats.deluxeRate = (deluxeBaseTotal_ > 0.0
        ? (prefix.deluxeBaseCurrent / deluxeBaseTotal_) * 100.0
        : 0.0)
        + (deluxeBreakTotal_ > 0
            ? (static_cast<double>(prefix.deluxeBreakCurrent) / static_cast<double>(deluxeBreakTotal_))
            : 0.0);
    stats.deluxeBreakCurrent = prefix.deluxeBreakCurrent;
    stats.deluxeBreakTotal = deluxeBreakTotal_;
    return stats;
}

}  // namespace miacode::preview::scene
