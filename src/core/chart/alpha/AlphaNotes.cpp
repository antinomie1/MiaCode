#include "core/chart/alpha/AlphaNotes.h"

#include <QHash>
#include <algorithm>
#include <array>
#include <optional>

namespace miacode::alpha {

NoteKey noteKey(const TimelineNoteMarker& note, Target component)
{
    if (component == Target::Slide || component == Target::SlideStar)
        return {note.stream, component, note.eachInStream, note.trackBreak, note.trackMine};
    if (note.type == u"slide" || note.type == u"wifi")
        return {note.stream, note.slideHeadUsesTapMaterial ? Target::Tap : Target::Star,
                note.eachInStream, note.headBreak, note.headMine};
    const auto type = note.type == u"touch" ? Target::Touch
        : note.type == u"touch_hold" ? Target::TouchHold
        : note.type == u"hold" ? Target::Hold
        : note.type == u"noise" ? Target::BlockArea
        : note.tapUsesStarMaterial ? Target::Star : Target::Tap;
    return {note.stream, type, note.eachInStream, note.isBreak, note.isMine};
}

void applyFakeFlags(QVector<TimelineNoteMarker>& notes, const QVector<Event>& events)
{
    if (std::none_of(events.begin(), events.end(), [](const Event& e) { return e.kind == Kind::Fake; }))
        return;

    using Switches = std::array<std::optional<bool>, int(Target::Count)>;
    QHash<int, Switches> streams;
    const auto enabled = [&](const NoteKey& key) {
        const auto it = streams.constFind(key.stream);
        if (it == streams.cend()) return false;
        const auto& state = it.value();
        if (key.mine && state[int(Target::Mine)]) return *state[int(Target::Mine)];
        if (key.isBreak && state[int(Target::Break)]) return *state[int(Target::Break)];
        if (!key.isBreak && key.each && state[int(Target::Each)]) return *state[int(Target::Each)];
        return state[int(key.type)].value_or(state[int(Target::Global)].value_or(false));
    };
    int next = 0;
    for (auto& note : notes) {
        while (next < events.size() && events[next].second <= note.second + 1e-7) {
            const auto& event = events[next++];
            if (event.kind == Kind::Fake)
                streams[event.stream][int(event.target)] = event.curve.to.x != 0;
        }
        note.fakeHead |= enabled(noteKey(note));
        if (note.type == u"slide" || note.type == u"wifi")
            note.fakeTrack |= enabled(noteKey(note, Target::Slide));
    }
}

// Muri operates on logical notes. A real head on a fake track is a standalone
// star tap; the opposite combination is a headless slide.
QVector<TimelineNoteMarker> judgeableNotes(const QVector<TimelineNoteMarker>& notes)
{
    const auto first = std::find_if(notes.cbegin(), notes.cend(), [](const auto& note) {
        return note.fakeHead || note.fakeTrack;
    });
    if (first == notes.cend()) return notes;
    QVector<TimelineNoteMarker> result;
    result.reserve(notes.size());
    for (const auto& note : notes) {
        // A blocked or group-assisted head contributes a judgment but
        // never generates a physical hand. A real slide body still runs.
        const bool skipHead = note.fakeHead || (note.noiseJudgment
            && (note.noiseJudgment->groupAssist || noiseMiss(note)));
        if (!skipHead && !note.fakeTrack) {
            result.append(note);
            continue;
        }
        if (note.type != u"slide" && note.type != u"wifi") continue;
        if (note.fakeTrack && (skipHead || !note.hasHeadStar)) continue;
        auto real = note;
        if (note.fakeTrack) {
            real.type = QStringLiteral("tap");
            real.tapUsesStarMaterial = !note.slideHeadUsesTapMaterial;
            real.isBreak = note.headBreak;
            real.isEx = note.headEx;
            real.isEach = note.headEach;
            real.isMine = note.headMine;
            real.trackMine = false;
            real.endLane = note.lane;
            real.slideTraceSecond = real.endSecond = -1;
        } else {
            real.hasHeadStar = false;
        }
        real.fakeHead = real.fakeTrack = false;
        result.append(std::move(real));
    }
    return result;
}

QVector<Event> shiftedEvents(const QVector<Event>& events, double firstSeconds)
{
    if (events.isEmpty() || firstSeconds == 0) return events;
    auto shifted = events;
    for (auto& event : shifted) event.second += firstSeconds;
    return shifted;
}

}  // namespace miacode::alpha
