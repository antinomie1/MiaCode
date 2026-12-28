#include "core/analysis/MuriDiagnosticCollector.h"

#include "common/TaskCancellation.h"

#include <algorithm>
#include <cmath>

#include <QSet>

#include "core/chart/model/TimelineData.h"
#include "core/chart/parser/SimaiParser.h"
#include "core/analysis/MuriAnalyzerInternal.h"
#include "core/chart/alpha/AlphaPath.h"
#include "core/analysis/MuriTypes.h"  // muriKindDisplayName, makeMarkerAnalysisKey

namespace miacode::muri::detail {

// File-local helpers (no header declaration — private to this TU).

void dedupeDenseOverlapDiagnostics(QVector<MuriDiagnostic>& diagnostics)
{
    QSet<qint64> overlapSeconds;
    const auto end = std::remove_if(diagnostics.begin(), diagnostics.end(), [&](const auto& diagnostic) {
        miacode::task::CancellationScope::checkpoint();
        if (diagnostic.kind != MuriKind::Overlap || diagnostic.detailKind == MuriDetailKind::MineContact
            || diagnostic.detailKind == MuriDetailKind::NoiseBlocked) return false;
        const qint64 second = static_cast<qint64>(std::llround(diagnostic.second * 1000000.0));
        if (overlapSeconds.contains(second)) return true;
        overlapSeconds.insert(second);
        return false;
    });
    diagnostics.erase(end, diagnostics.end());
    diagnostics.squeeze();
}

// --- MuriDiagnosticCollector ---------------------------------------------------

void MuriDiagnosticCollector::addDiagnostic(
    MuriKind kind,
    MuriAlertLevel alertLevel,
    double second,
    const TimelineNoteMarker& marker,
    const QString& markerKey,
    const QString& detail,
    const DiagnosticAnchor& anchor,
    MuriDetailKind detailKind,
    const MuriDetailArgs& detailArgs)
{
    MuriDiagnostic diagnostic;
    diagnostic.kind = kind;
    diagnostic.alertLevel = alertLevel;
    diagnostic.second = second;
    diagnostic.anchorSecond = anchor.valid ? anchor.second : diagnostic.second;
    diagnostic.line = anchor.valid ? anchor.line : marker.sourceLine;
    diagnostic.col = anchor.valid ? anchor.col : marker.sourceCol;
    diagnostic.markerKey = markerKey;
    diagnostic.title = muriKindDisplayName(kind, true);
    diagnostic.detail = detail;
    diagnostic.detailKind = detailKind;
    diagnostic.detailArgs = detailArgs;
    diagnostics.append(diagnostic);
}

void MuriDiagnosticCollector::addSimpleNoteDiagnostic(
    MuriKind kind,
    MuriAlertLevel alertLevel,
    double second,
    const JudgeableSimpleNote& note,
    const QString& detail,
    const DiagnosticAnchor& anchor,
    MuriDetailKind detailKind,
    const MuriDetailArgs& detailArgs)
{
    MuriDiagnostic diagnostic;
    diagnostic.kind = kind;
    diagnostic.alertLevel = alertLevel;
    diagnostic.second = second;
    diagnostic.anchorSecond = anchor.valid ? anchor.second : diagnostic.second;
    diagnostic.line = anchor.valid ? anchor.line : note.line;
    diagnostic.col = anchor.valid ? anchor.col : note.col;
    diagnostic.markerKey = note.markerKey;
    diagnostic.title = muriKindDisplayName(kind, true);
    diagnostic.detail = detail;
    diagnostic.detailKind = detailKind;
    diagnostic.detailArgs = detailArgs;
    diagnostics.append(diagnostic);
}

void MuriDiagnosticCollector::addSimpleJudgeSpriteEvent(
    const JudgeableSimpleNote& note,
    MuriSimpleJudgeEffect simpleEffect)
{
    if (!note.judged || !note.judgeBad || note.pad.isEmpty()) {
        return;
    }

    MuriJudgeSpriteEvent event;
    event.kind = MuriJudgeSpriteKind::Simple;
    event.simpleEffect = simpleEffect;
    event.second = note.judgeSecond;
    event.spawnSecond = event.second;
    if (note.marker != nullptr
        && (note.type == QLatin1String("hold") || note.type == QLatin1String("touch_hold"))
        && note.marker->endSecond >= 0.0) {
        event.spawnSecond = qMax(event.second, note.marker->endSecond);
    }
    event.markerKey = note.markerKey;
    event.pad = note.pad;
    judgeSpriteEvents.append(event);
}

bool MuriDiagnosticCollector::appendSlideJudgeSpriteEvent(const TimelineNoteMarker& marker, double judgeSecond)
{
    const int lane = qBound(1, marker.endLane, 8);
    if (lane < 1 || lane > 8) {
        return false;
    }

    MuriJudgeSpriteEvent event;
    event.second = judgeSecond;
    event.spawnSecond = event.second;
    event.markerKey = makeMarkerAnalysisKey(marker);
    event.lane = lane;

    if (marker.type == QLatin1String("wifi")) {
        event.kind =
            (lane == 1 || lane == 2 || lane == 7 || lane == 8)
            ? MuriJudgeSpriteKind::WifiUp
            : MuriJudgeSpriteKind::WifiDown;
        judgeSpriteEvents.append(event);
        return true;
    }

    const QString segmentKey = !marker.slideSegmentKeys.isEmpty()
        ? marker.slideSegmentKeys.constLast()
        : marker.slideTrackKey;
    const auto arc = alpha::judgeArc(segmentKey);
    if (arc == alpha::JudgeArc::CounterClockwise) {
        event.kind = MuriJudgeSpriteKind::SlideCircleCcw;
    } else if (arc == alpha::JudgeArc::Clockwise) {
        event.kind = MuriJudgeSpriteKind::SlideCircleCw;
    } else {
        event.kind = MuriJudgeSpriteKind::SlideStraight;
    }

    judgeSpriteEvents.append(event);
    return true;
}

void MuriDiagnosticCollector::addMineContact(const TimelineNoteMarker& marker, double second, bool track)
{
    const bool star = !track && (marker.headMine || isSlideLike(marker));
    const auto key = star ? slideHeadStarMarkerKey(marker) : makeMarkerAnalysisKey(marker);
    MuriDetailArgs args;
    args.left = track ? marker.slideDisplayKey : notePad(marker);
    constexpr auto kind = MuriDetailKind::MineContact;
    addDiagnostic(MuriKind::Overlap, MuriAlertLevel::Muri, second, marker, key,
                  renderMuriDetail(kind, args, SimaiValidationLocale::English), {}, kind, args);

    if (track) {
        if (appendSlideJudgeSpriteEvent(marker, second)) {
            judgeSpriteEvents.last().simpleEffect = MuriSimpleJudgeEffect::Miss;
            judgeSpriteEvents.last().mineContact = true;
        }
    } else {
        MuriJudgeSpriteEvent event;
        event.kind = MuriJudgeSpriteKind::Simple;
        event.simpleEffect = MuriSimpleJudgeEffect::Miss;
        event.mineContact = true;
        event.second = event.spawnSecond = second;
        event.markerKey = key;
        event.pad = args.left;
        judgeSpriteEvents.append(event);
    }
}

void MuriDiagnosticCollector::addNoiseContact(
    const TimelineNoteMarker& marker, double second, const QString& trackPad)
{
    const bool track = !trackPad.isEmpty();
    if (!track && !marker.noiseJudgment) return;
    const auto key = !track && isSlideLike(marker) ? slideHeadStarMarkerKey(marker) : makeMarkerAnalysisKey(marker);
    MuriDetailArgs args;
    args.left = track ? trackPad : notePad(marker);
    const auto grade = track ? alpha::NoiseGrade::Miss : marker.noiseJudgment->grade;
    MuriSimpleJudgeEffect effect;
    switch (grade) {
    case alpha::NoiseGrade::Miss:
        args.right = QStringLiteral("Miss");
        effect = MuriSimpleJudgeEffect::Miss;
        break;
    case alpha::NoiseGrade::Perfect:
        args.right = QStringLiteral("Fast Perfect");
        effect = MuriSimpleJudgeEffect::FastPerfect;
        break;
    case alpha::NoiseGrade::Great:
        args.right = QStringLiteral("Fast Great");
        effect = MuriSimpleJudgeEffect::Great;
        break;
    case alpha::NoiseGrade::Good:
        args.right = marker.noiseJudgment->missedHead ? QStringLiteral("Late Good") : QStringLiteral("Fast Good");
        effect = MuriSimpleJudgeEffect::Good;
        break;
    case alpha::NoiseGrade::Critical:
        return;
    }
    constexpr auto kind = MuriDetailKind::NoiseBlocked;
    const auto alert = grade == alpha::NoiseGrade::Miss ? MuriAlertLevel::Muri : MuriAlertLevel::Warning;
    addDiagnostic(MuriKind::Overlap, alert, second, marker, key,
                  renderMuriDetail(kind, args, SimaiValidationLocale::English), {}, kind, args);
    if (track) {
        if (appendSlideJudgeSpriteEvent(marker, second)) judgeSpriteEvents.last().simpleEffect = effect;
    } else {
        MuriJudgeSpriteEvent event;
        event.kind = MuriJudgeSpriteKind::Simple;
        event.simpleEffect = effect;
        event.second = event.spawnSecond = second;
        event.markerKey = key;
        event.pad = args.left;
        judgeSpriteEvents.append(event);
    }
}

void MuriDiagnosticCollector::finalize()
{
    std::sort(diagnostics.begin(), diagnostics.end(), [](const MuriDiagnostic& a, const MuriDiagnostic& b) {
        miacode::task::CancellationScope::checkpoint();
        if (!qFuzzyCompare(a.second + 1.0, b.second + 1.0)) {
            return a.second < b.second;
        }
        if (a.line != b.line) {
            return a.line < b.line;
        }
        return a.col < b.col;
    });
    dedupeDenseOverlapDiagnostics(diagnostics);
    std::sort(judgeSpriteEvents.begin(), judgeSpriteEvents.end(), [](const MuriJudgeSpriteEvent& a, const MuriJudgeSpriteEvent& b) {
        miacode::task::CancellationScope::checkpoint();
        if (!qFuzzyCompare(a.second + 1.0, b.second + 1.0)) {
            return a.second < b.second;
        }
        if (!qFuzzyCompare(a.spawnSecond + 1.0, b.spawnSecond + 1.0)) {
            return a.spawnSecond < b.spawnSecond;
        }
        if (a.kind != b.kind) {
            return static_cast<int>(a.kind) < static_cast<int>(b.kind);
        }
        if (a.pad != b.pad) {
            return a.pad < b.pad;
        }
        return a.markerKey < b.markerKey;
    });
}

}  // namespace miacode::muri::detail
