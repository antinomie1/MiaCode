#pragma once

#include <QVector>
#include <algorithm>
#include <array>
#include <memory>

struct TimelineNoteMarker;

namespace miacode::alpha {

struct NoiseSpan {
    double start;
    double end;
};

using NoiseTimeline = std::array<QVector<NoiseSpan>, 33>;

// Warning frames never gate input. Positive durations are half-open, so an
// equal-time release and new block on one sensor form one continuous span.
inline void appendNoiseSpan(QVector<NoiseSpan>& spans, double start, double end)
{
    if (end <= start) return;
    if (!spans.isEmpty() && spans.back().end >= start)
        spans.back().end = std::max(spans.back().end, end);
    else
        spans.append({start, end});
}

inline const NoiseSpan* activeNoise(const QVector<NoiseSpan>& ranges, double time)
{
    const auto it = std::upper_bound(ranges.cbegin(), ranges.cend(), time,
        [](double t, const NoiseSpan& span) { return t < span.start; });
    return it != ranges.cbegin() && time < (it - 1)->end ? &*(it - 1) : nullptr;
}

template<class F>
void forEachOpenSpan(const QVector<NoiseSpan>& ranges, double start, double end, F visit)
{
    auto it = std::upper_bound(ranges.cbegin(), ranges.cend(), start,
        [](double t, const NoiseSpan& span) { return t < span.end; });
    while (it != ranges.cend() && it->start < end) {
        if (start < it->start) visit(start, it->start);
        start = it->end;
        ++it;
    }
    if (start < end) visit(start, end);
}

enum class NoiseGrade { Critical, Perfect, Great, Good, Miss };

// Offsets are relative to the authored note. Applying a first/clip offset
// must move input, feedback and sound together, including on a seek.
struct NoiseJudgment {
    QVector<NoiseSpan> gaps;
    double delay = 0;
    NoiseGrade grade = NoiseGrade::Critical;
    bool missedHead = false;
    bool groupAssist = false;
};

std::unique_ptr<NoiseTimeline> noiseTimeline(const QVector<TimelineNoteMarker>& notes);
void applyNoiseJudgments(QVector<TimelineNoteMarker>& notes);

}  // namespace miacode::alpha
