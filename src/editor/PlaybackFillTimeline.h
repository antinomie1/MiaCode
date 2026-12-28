#pragma once

#include "core/chart/model/TimelineData.h"

#include <QStringView>
#include <QVector>

namespace miacode::editor {

enum class PlaybackFillColor { Tap, Slide, Each, Break, Touch, Mine };

// Half-open UTF-16 ranges in the editor. Only a slide has both a head
// and a moving body. All times already include the chart's first offset.
struct PlaybackFillSpan {
    int begin = 0;
    int headEnd = 0;
    int end = 0;
    PlaybackFillColor headColor = PlaybackFillColor::Tap;
    PlaybackFillColor bodyColor = PlaybackFillColor::Tap;
    bool slide = false;
    double start = 0;
    double fillStart = 0;
    double fillEnd = 0;
    double noteEnd = 0;

    double progress(double second) const;
    double opacity(double second) const;
};

class PlaybackFillTimeline
{
public:
    PlaybackFillTimeline(QStringView chart, const QVector<TimelineNoteMarker>& markers);
    void activeAt(double second, QVector<int>& result) const;
    const PlaybackFillSpan& span(int index) const { return spans_.at(index); }

private:
    struct Entry : PlaybackFillSpan {
        double latestEnd = 0;
    };
    double indexRange(int first, int end);
    void collect(int first, int end, double second, QVector<int>& result) const;
    QVector<Entry> spans_;
};

}  // namespace miacode::editor
