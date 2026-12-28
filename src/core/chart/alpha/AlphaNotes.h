#pragma once

#include "core/chart/alpha/AlphaSyntax.h"
#include "core/chart/model/TimelineData.h"

namespace miacode::alpha {

struct NoteKey {
    int stream;
    Target type;
    bool each;
    bool isBreak;
    bool mine;
};

NoteKey noteKey(const TimelineNoteMarker& note, Target component = Target::Global);
void applyFakeFlags(QVector<TimelineNoteMarker>& notes, const QVector<Event>& events);
QVector<TimelineNoteMarker> judgeableNotes(const QVector<TimelineNoteMarker>& notes);
QVector<Event> shiftedEvents(const QVector<Event>& events, double firstSeconds);

}  // namespace miacode::alpha
