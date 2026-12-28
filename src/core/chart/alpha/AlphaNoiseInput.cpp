// Adapted from MajdataViewAlpha's NoiseZoneTimeline, TapBase, TouchDrop,
// HoldDrop and TouchHoldDrop (GPL-3.0). The visible player uses Classic
// autoplay. The analysis layer also checks physical sensor contacts.
#include "core/chart/alpha/AlphaNoiseInput.h"

#include "common/TaskCancellation.h"
#include "core/chart/alpha/AlphaPath.h"
#include "core/chart/alpha/AlphaSensors.h"

#include <QHash>
#include <utility>

namespace miacode::alpha {

std::unique_ptr<NoiseTimeline> noiseTimeline(const QVector<TimelineNoteMarker>& notes)
{
    std::unique_ptr<NoiseTimeline> timeline;
    // Parsed markers from all streams share one chronological order.
    for (const auto& note : notes) {
        if (note.type != u"noise" || note.endSecond <= note.second) continue;
        const int sensor = sensorIndex(note.touchPad);
        if (sensor < 0) continue;
        if (!timeline) timeline = std::make_unique<NoiseTimeline>();
        appendNoiseSpan((*timeline)[sensor], note.second, note.endSecond);
    }
    return timeline;
}

namespace {

constexpr double keyWindow = .15;
constexpr double touchWindow = .316667;

NoiseGrade holdGrade(const NoiseJudgment& hit, double duration, bool touch)
{
    const double guard = touch ? .25 : .1;
    const double missed = hit.missedHead ? (touch ? touchWindow : keyWindow) : 0;
    const double effective = duration - guard - .2 - missed;
    if (effective <= 0) return hit.missedHead ? NoiseGrade::Miss : NoiseGrade::Critical;

    // View starts counting idle time only after resolving the head, and
    // ignores the last twelve 60 Hz frames. Integrate actual clipped spans.
    double idle = 0;
    for (const auto& gap : hit.gaps) {
        const double first = std::max({gap.start, guard, hit.delay});
        idle += std::max(0., std::min(gap.end, duration - .2) - first);
    }
    const double fraction = 1 - idle / effective;
    if (hit.missedHead) return fraction >= .05 ? NoiseGrade::Good : NoiseGrade::Miss;
    if (idle <= 0) return NoiseGrade::Critical;
    if (fraction >= .67) return NoiseGrade::Perfect;
    if (fraction >= .33) return NoiseGrade::Great;
    return NoiseGrade::Good;
}

std::shared_ptr<NoiseJudgment> evaluate(const TimelineNoteMarker& note, const QVector<NoiseSpan>& spans)
{
    const bool hold = note.type == u"hold" || note.type == u"touch_hold";
    const bool touch = note.type == u"touch" || note.type == u"touch_hold";
    const double window = touch ? touchWindow : keyWindow;
    const double time = note.second;
    const auto* head = activeNoise(spans, time);
    if (!head && !hold) return {};
    const auto first = std::upper_bound(spans.cbegin(), spans.cend(), time,
        [](double t, const NoiseSpan& span) { return t < span.end; });
    if (!head && (first == spans.cend() || first->start >= note.endSecond)) return {};

    auto hit = std::make_shared<NoiseJudgment>();
    if (head) {
        hit->missedHead = head->end > time + window;
        hit->delay = hit->missedHead ? window : head->end - time;
        if (hit->missedHead) hit->grade = NoiseGrade::Miss;
    }
    if (hold) {
        for (auto it = first; it != spans.cend() && it->start < note.endSecond; ++it) {
            // After a successful head PlayHoldEffect keeps running during
            // the lead/tail guards, even if a new X starts there.
            const double start = it->start <= time ? 0 : std::max(it->start - time, touch ? .25 : .1);
            if (start > 0 && start >= note.endSecond - time - .2) continue;
            appendNoiseSpan(hit->gaps, start, std::min(it->end, note.endSecond) - time);
        }
        hit->grade = holdGrade(*hit, note.endSecond - time, touch);
    }
    return hit;
}

// JsonDataLoader.TOUCH_GROUPS. A strict majority of a connected Touch
// group can finish the remaining fans without pressing a blocked sensor.
bool adjacent(int a, int b)
{
    if (a > b) std::swap(a, b);
    if (a == b) return true;
    if (a < 8 && b < 16) return a + 8 == b;
    if (a >= 8 && b < 16) return b - a == 1 || b - a == 7;
    if (b == 16) return a >= 8;
    if (a == 16) return false;
    if (a >= 17) return a + 8 == b;
    if (a >= 8 && b < 25) return false;
    return ((b - 17) & 7) == (a & 7) || ((b - 17) & 7) == ((a + 1) & 7);
}

void completeGroup(QVector<TimelineNoteMarker>& notes, QVector<int>& group)
{
    while (group.size() >= 3) {
        QVector<int> component{group.takeLast()};
        for (int i = 0; i < component.size(); ++i) {
            const int current = sensorIndex(notes.at(component.at(i)).touchPad);
            for (int j = group.size() - 1; j >= 0; --j) {
                if (adjacent(current, sensorIndex(notes.at(group.at(j)).touchPad)))
                    component.append(group.takeAt(j));
            }
        }
        QVector<double> hits;
        for (int index : std::as_const(component)) {
            const auto& result = notes.at(index).noiseJudgment;
            if (!result || !result->missedHead) hits.append(result ? result->delay : 0);
        }
        if (hits.size() * 2 <= component.size()) continue;
        std::sort(hits.begin(), hits.end());
        const double majority = hits.at(component.size() / 2);
        for (int index : std::as_const(component)) {
            auto& result = notes[index].noiseJudgment;
            if (!result || (!result->missedHead && result->delay <= majority)) continue;
            auto assisted = std::make_shared<NoiseJudgment>();
            assisted->delay = majority;
            assisted->groupAssist = true;
            result = std::move(assisted);
        }
    }
}

}  // namespace

void applyNoiseJudgments(QVector<TimelineNoteMarker>& notes)
{
    const auto timeline = noiseTimeline(notes);
    if (!timeline) return;
    QHash<QPair<int, int>, QVector<int>> touchGroups;
    for (int index = 0; index < notes.size(); ++index) {
        miacode::task::CancellationScope::checkpoint();
        auto& note = notes[index];
        if (note.fakeHead || note.isMine || note.headMine
            || (!note.hasHeadStar && (note.type == u"slide" || note.type == u"wifi"))) continue;
        const int sensor = startSensor(note);
        if (sensor < 0) continue;
        const auto& spans = (*timeline)[sensor];
        if (!spans.isEmpty()) note.noiseJudgment = evaluate(note, spans);
        if (note.type == u"touch" && note.eachGroupId >= 0)
            touchGroups[{note.stream, note.eachGroupId}].append(index);
    }
    for (auto& group : touchGroups) completeGroup(notes, group);
}

}  // namespace miacode::alpha
