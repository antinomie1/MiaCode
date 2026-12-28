#include "core/chart/alpha/AlphaExportRange.h"
#include "core/chart/alpha/AlphaPath.h"
#include "timeline/model/Model.h"

#include "core/chart/alpha/AlphaSource.h"
#include "core/chart/parser/SimaiParser.h"
#include "core/chart/model/TimelineMarkerOffset.h"
#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewFrameState.h"
#include <QHash>
#include <QRegularExpression>
#include <QTextDocument>

#include <algorithm>
#include <limits>
#include <utility>

#include "timeline/model/Internals.h"

namespace miacode::timeline::model {

using namespace miacode::timeline::model::detail;

namespace {

constexpr int kDefaultMeterNumerator = 4;
constexpr int kDefaultMeterDenominator = 4;

// The line scanner cannot see a quoted command ending on another line.
// Hide its payload without changing the row lengths or cursor offsets.
void maskMultilineCommands(QString& text)
{
    if (!text.contains(u'"')) return;
    for (int i = 0; i < text.size(); ++i) {
        if (QStringView(text).mid(i, 2) == u"||") {
            i = text.indexOf(u'\n', i);
            if (i < 0) return;
        } else if (alpha::startsCommand(text, i)) {
            const int close = alpha::commandEnd(text, i);
            if (close < 0) continue;
            if (QStringView(text).mid(i, close - i).contains(u'\n')) {
                for (int j = i; j <= close; ++j)
                    if (text.at(j) != u'\n' && text.at(j) != u'\r') text[j] = u' ';
            }
            i = close;
        }
    }
}

bool needsNoteProjection(const QString& text)
{
    // The incremental scanner handles standard simai. Only route extended
    // endpoints through the full path parser.
    static const QRegularExpression extensions(QStringLiteral(
        R"([1-8]d|[1-8][?b!fmx@]*[PQK]|[A-E][1-8]?[?b!fmx]*[-<>^vVpqPQAK]|[-<>^vVpqPQ][A-E]|r[pq]|[A-C][0-9]*[A-CK]|[0-9]K)"));
    return alpha::usesStaggeredNotes(text) || text.contains(u"<BOUNCE*", Qt::CaseInsensitive)
        || (text.contains(u'"') && text.contains(u'<'))
        || text.contains(u"~[") || text.contains(u'X') || text.contains(extensions);
}

// Keep the timeline and exporter on the same absolute clock as the scene.
// No image assets are needed for these timing-only frames.
preview::scene::PreviewFrameState motionFrame(const SimaiParseResult& parsed, double first,
                                              double tapSpeed, double touchSpeed)
{
    preview::scene::PreviewFrameState frame;
    frame.noteMarkers = offset::shiftedNoteMarkers(parsed.noteMarkers, first, offset::NonFiniteHandling::PassThrough);
    frame.alphaEvents = parsed.playbackEvents(first);
    frame.render.tapFlowSpeed = tapSpeed;
    frame.render.touchFlowSpeed = touchSpeed;
    frame.alphaScene = preview::scene::prepareAlphaScene(frame);
    return frame;
}

QHash<quint64, double> selectionOnsets(const QString& text, const simai::SimaiTimingMetadata& metadata,
                                      double first, double tapSpeed, double touchSpeed)
{
    // Selection export is infrequent. Avoid retaining a second set of note
    // geometry, and only prepare it for charts with authored motion.
    static const QRegularExpression motion(QStringLiteral(R"(<(?:SV|HS|SPAWN|SPAWNMODE|DESTROY|BOUNCE)\*|~\[)"),
                                           QRegularExpression::CaseInsensitiveOption);
    if (!text.contains(motion)) return {};
    const auto parsed = SimaiParser::parseForTimeline(text, metadata);
    if (parsed.alphaSource.isEmpty()) return {}; // Use the original per-marker HS lead-in.
    const auto frame = motionFrame(parsed, first, tapSpeed, touchSpeed);
    QHash<quint64, double> onsets;
    for (const auto& marker : frame.noteMarkers) {
        double start = preview::scene::alphaVisibleStart(frame, marker);
        if (marker.type == u"slide" || marker.type == u"wifi") {
            const auto track = marker.second - preview::scene::alphaTrackTiming(frame, marker).appearLeadInSeconds;
            start = marker.hasHeadStar ? std::min(start, track) : track;
        }
        const auto key = locationId(marker.sourceLine, marker.sourceCol);
        onsets.insert(key, std::min(start, onsets.value(key, start)));
    }
    return onsets;
}

void applyInitialTimingMetadata(
    int* meterNumerator,
    int* meterDenominator,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    if (meterNumerator == nullptr || meterDenominator == nullptr) {
        return;
    }
    *meterNumerator = timingMetadata.wholeTimeSignatureValid
        ? timingMetadata.wholeTimeSignatureNumerator
        : kDefaultMeterNumerator;
    *meterDenominator = timingMetadata.wholeTimeSignatureValid
        ? timingMetadata.wholeTimeSignatureDenominator
        : kDefaultMeterDenominator;
}

}  // namespace

void Model::clear(bool releaseStorage)
{
    if (releaseStorage) {
        *this = Model();
        return;
    }
    nextLineId_ = 1;
    nextEachGroupId_ = 0;
    lines_.clear();
    sourceText_.clear();
    snapshot_.lines.clear();
    snapshot_.firstExplicitMeterSecond = std::numeric_limits<double>::infinity();
    snapshot_.bounceStarts.clear();
    snapshot_.measureLineSeconds.clear();
    snapshot_.measureLineMeterNumerators.clear();
    snapshot_.measureLineMeterDenominators.clear();
    snapshot_.measureLineBeatStepSeconds.clear();
    snapshot_.noteVisualEndPrefixMaxWithSlideTracks.clear();
    snapshot_.noteVisualEndPrefixMaxWithoutSlideTracks.clear();
    snapshot_.trailingMeasureLineStartSecond = 0.0;
    snapshot_.trailingMeasureLineStepSeconds = 0.0;
    snapshot_.trailingMeasureLineMeterNumerator = 4;
    snapshot_.trailingMeasureLineMeterDenominator = 4;
    snapshot_.durationSeconds = 0.0;
    snapshot_.minimumSecond = -0.5;
    snapshot_.maximumSecond = 1.0;
    cursorAnchorsBySecond_.clear();
    previewFollowBindings_.clear();
    linesWithNotes_.clear();
}

bool Model::rebuildFromText(
    const QString& text,
    double firstSeconds,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    auto source = alpha::scanSource(text);
    bool streams = false;
    for (const auto& span : std::as_const(source.regions)) {
        if (span.kind == alpha::RegionKind::Meter)
            source.mainText.replace(span.start, span.end - span.start, text.mid(span.start, span.end - span.start));
        streams |= span.kind == alpha::RegionKind::Stream;
    }
    maskMultilineCommands(source.mainText);
    QVector<QString> lines = source.mainText.split(QLatin1Char('\n')).toVector();
    if (lines.isEmpty()) {
        lines.append(QString());
    }
    const bool rebuilt = rebuildFromLineTexts(lines, firstSeconds, timingMetadata);
    for (const auto& span : std::as_const(source.regions)) {
        if (span.kind != alpha::RegionKind::Meter) continue;
        const int line = lineIndexForStoredPosition(span.start);
        snapshot_.firstExplicitMeterSecond = timelineSecondForCursor(
            line + 1, span.start - lines_.at(line).startPosition + 1);
        break;
    }
    if (streams || needsNoteProjection(text)) {
        if (streams) {
            // Restore stream bodies for editor following after the main
            // clock has advanced. Keep comments and delimiters masked.
            for (const auto& span : std::as_const(source.regions)) {
                if (span.kind != alpha::RegionKind::Stream) continue;
                const int length = span.contentEnd - span.contentStart;
                const auto body = alpha::scanSource(text.mid(span.contentStart, length)).mainText;
                source.mainText.replace(span.contentStart, length, body);
            }
            maskMultilineCommands(source.mainText);
            for (auto& row : lines_)
                row.text = source.mainText.mid(row.startPosition, row.text.size());
        }
        projectExtendedNotes(SimaiParser::parseForTimeline(text, timingMetadata), firstSeconds);
        rebuildAnchorLineIndices();
        rebuildFollowSelectionSpans();
        if (streams) {
            // Spans were found in document order. The main line can start
            // before the last overlay anchor. Follow a visible body on ties.
            std::stable_sort(previewFollowBindings_.begin(), previewFollowBindings_.end(),
                [](const auto& a, const auto& b) {
                    if (a.startSecond != b.startSecond) return a.startSecond < b.startSecond;
                    return !a.span.hasVisibleBody && b.span.hasVisibleBody;
                });
            double next = std::numeric_limits<double>::infinity();
            for (auto it = previewFollowBindings_.rbegin(); it != previewFollowBindings_.rend(); ++it) {
                it->endSecondExclusive = next;
                next = it->startSecond;
            }
        }
        rebuildSnapshotDuration();
    }
    sourceText_ = text;
    firstSeconds_ = firstSeconds;
    timingMetadata_ = timingMetadata;
    return rebuilt;
}

void Model::appendMediaMarker(Line& row, const alpha::Event& event, double firstSeconds)
{
    const double second = event.second + firstSeconds;
    const bool enabled = event.arguments.value(0).compare(u"True", Qt::CaseInsensitive) == 0;
    row.media.append({second - row.startSecond, event.name, enabled ? event.arguments.value(1) : QString()});
    row.endSecond = qMax(row.endSecond, second);
}

// Overlay rows may outlast the main row or travel at another subdivision.
// Project the authoritative markers instead of advancing the main cursor.
void Model::projectExtendedNotes(const SimaiParseResult& parsed, double firstSeconds)
{
    if (std::any_of(parsed.alphaEvents.cbegin(), parsed.alphaEvents.cend(),
            [](const auto& event) { return event.kind == alpha::Kind::Bounce; })) {
        // Takeoff depends on chart SV and HS, independent of the user's
        // preview flow speed. Keep the first crossing even in Rewind mode.
        constexpr auto speed = preview_gameplay::kPreviewTimingDefaultFlowSpeed;
        const auto frame = motionFrame(parsed, firstSeconds, speed, speed);
        for (const auto& marker : frame.noteMarkers) {
            const double lead = preview::scene::alphaBounceLead(frame, marker);
            if (lead > kTimelineEpsilon)
                snapshot_.bounceStarts.append({marker.second - lead, marker.lane, marker.dZone});
        }
    }
    for (auto& line : lines_) {
        line.render.notes.clear();
        line.render.media.clear();
        line.hasNotes = false;
    }
    for (const auto& event : parsed.alphaEvents) {
        if (event.kind == alpha::Kind::Media && event.sourceLine >= 1 && event.sourceLine <= lines_.size())
            appendMediaMarker(lines_[event.sourceLine - 1].render, event, firstSeconds);
    }
    for (const auto& m : parsed.noteMarkers) {
        if (m.sourceLine < 1 || m.sourceLine > lines_.size()) continue;
        auto& row = lines_[m.sourceLine - 1];
        const double base = row.render.startSecond - firstSeconds;
        Note note;
        note.secondOffset = m.second - base;
        note.endSecondOffset = m.endSecond < 0 ? -1 : m.endSecond - base;
        note.slideTraceSecondOffset = m.slideTraceSecond < 0 ? -1 : m.slideTraceSecond - base;
        note.sourceCol = m.sourceCol;
        note.hsMultiplier = m.hsMultiplier;
        note.lane = m.lane;
        note.endLane = m.endLane;
        note.eachGroupId = m.eachGroupId;
        note.kind = m.type == u"slide" ? NoteKind::Slide : m.type == u"wifi" ? NoteKind::Wifi
            : m.type == u"touch_hold" ? NoteKind::TouchHold : m.type == u"touch" ? NoteKind::Touch
            : m.type == u"hold" ? NoteKind::Hold : NoteKind::Tap;
        note.flags = (m.hasHeadStar ? HasHeadStar : 0) | (m.isEach ? IsEach : 0)
            | (m.isBreak ? IsBreak : 0) | (m.isEx ? IsEx : 0) | (m.isFirework && !m.fakeHead && !m.headMine
                && (!m.isMine || note.kind == NoteKind::Touch || note.kind == NoteKind::TouchHold) ? IsFirework : 0)
            | (m.slideEach ? SlideEach : 0) | (m.sameHeadSlide ? SameHeadSlide : 0)
            | (m.headEach ? HeadEach : 0) | (m.headBreak ? HeadBreak : 0) | (m.headEx ? HeadEx : 0)
            | (m.trackBreak ? TrackBreak : 0) | (m.tapUsesStarMaterial ? TapUsesStarMaterial : 0)
            | (m.tapStarDouble ? TapStarDouble : 0) | (m.slideHeadUsesTapMaterial ? SlideHeadUsesTapMaterial : 0)
            | (m.headlessImmediate ? HeadlessImmediate : 0) | (m.isMine || m.headMine ? IsMine : 0)
            | (m.trackMine ? TrackMine : 0);
        if (m.type == u"noise") {
            note.kind = NoteKind::TouchHold;
            note.flags |= IsNoiseZone;
        }
        if (m.dZone) note.flags |= IsDZone;
        if (note.kind == NoteKind::Slide || note.kind == NoteKind::Wifi) {
            // The canonical path retains C and distinguishes D1 (Touch)
            // from 1d (key), unlike the numeric lane fields.
            const QStringView path(m.slideDisplayKey);
            if (!path.isEmpty() && QStringView(u"ABCDE").contains(path.front())) note.lane = 9;
            if (path.endsWith(u'C') || (path.size() >= 2 && QStringView(u"ABDE").contains(path[path.size() - 2]))) {
                note.endLane = 9;
            } else if (path.endsWith(u'd')) {
                note.flags |= EndsInDZone;
            }
        }
        row.render.notes.append(note);
        const double second = m.second + firstSeconds;
        if (!row.hasNotes) row.firstNoteSecond = second;
        row.hasNotes = true;
        row.lastNoteSecond = second;
        row.render.endSecond = qMax(row.render.endSecond, qMax(second, m.endSecond + firstSeconds));
    }
    for (const auto& beat : parsed.streamBeats) {
        if (beat.sourceLine < 1 || beat.sourceLine > lines_.size()) continue;
        auto& row = lines_[beat.sourceLine - 1];
        auto& anchors = row.cursorCache.segmentStarts;
        const double offset = beat.second + firstSeconds - row.render.startSecond;
        if (beat.sourceCol == 1 && !anchors.isEmpty() && anchors.front().sourceCol == 1)
            anchors.front().secondOffset = offset;
        else
            anchors.append({beat.sourceCol, -1, offset});
    }
    for (auto& row : lines_) {
        auto& anchors = row.cursorCache.segmentStarts;
        // An Alpha backtick delays the next group only within its slot.
        if (row.text.contains(u'`')) {
            int last = -1;
            for (const auto& note : std::as_const(row.render.notes)) {
                if (last == note.sourceCol) continue;
                int at = note.sourceCol - 2;
                while (at >= 0 && row.text.at(at).isSpace()) --at;
                if (at >= 0 && row.text.at(at) == u'`') {
                    anchors.append({note.sourceCol, -1, note.secondOffset});
                    last = note.sourceCol;
                }
            }
        }
        std::stable_sort(anchors.begin(), anchors.end(), [](const auto& a, const auto& b) {
            return a.sourceCol < b.sourceCol;
        });
        rebuildFollowSelectionRanges(&row);
    }
}

bool Model::updateFromText(const QString& text, double firstSeconds,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    if (lines_.isEmpty() || firstSeconds_ != firstSeconds || timingMetadata_ != timingMetadata)
        return rebuildFromText(text, firstSeconds, timingMetadata);
    if (sourceText_ == text) return false;
    int begin = 0;
    const int commonLength = qMin(sourceText_.size(), text.size());
    while (begin < commonLength && sourceText_.at(begin) == text.at(begin)) ++begin;
    int oldEnd = sourceText_.size(), newEnd = text.size();
    while (oldEnd > begin && newEnd > begin && sourceText_.at(oldEnd - 1) == text.at(newEnd - 1)) {
        --oldEnd;
        --newEnd;
    }
    return applyTextChange(text, begin, oldEnd - begin, newEnd - begin, firstSeconds, timingMetadata);
}

bool Model::rebuildFromDocument(
    const QTextDocument* document,
    double firstSeconds,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    if (document == nullptr) {
        return rebuildFromText(QString(), firstSeconds, timingMetadata);
    }
    return rebuildFromText(document->toPlainText(), firstSeconds, timingMetadata);
}

bool Model::applyTextChange(
    const QString& text,
    int position,
    int charsRemoved,
    int charsAdded,
    double firstSeconds,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    if (lines_.isEmpty() || alpha::hasRegions(text) || alpha::hasRegions(sourceText_)
        || needsNoteProjection(text) || needsNoteProjection(sourceText_)) {
        return rebuildFromText(text, firstSeconds, timingMetadata);
    }

    const int startLineIndex = lineIndexForStoredPosition(position);
    const int oldEndLineIndex = charsRemoved > 0
        ? lineIndexForStoredPosition(position + charsRemoved)
        : startLineIndex;
    const int boundedNewEndPosition = qBound(0, position + charsAdded, text.size());
    const int replacementStart = lines_.at(startLineIndex).startPosition;
    const int nextNewline = text.indexOf(QLatin1Char('\n'), boundedNewEndPosition);
    const int replacementEnd = nextNewline >= 0 ? nextNewline : text.size();
    const QStringList replacementLines = text.mid(
        replacementStart, replacementEnd - replacementStart).split(QLatin1Char('\n'));

    const int replaceCount = qMax(0, oldEndLineIndex - startLineIndex + 1);
    if (replacementLines.size() > replaceCount) {
        lines_.insert(startLineIndex + replaceCount, replacementLines.size() - replaceCount, LineState());
    } else if (replacementLines.size() < replaceCount) {
        lines_.erase(lines_.begin() + startLineIndex + replacementLines.size(),
            lines_.begin() + startLineIndex + replaceCount);
    }
    for (int insertIndex = 0; insertIndex < replacementLines.size(); ++insertIndex) {
        LineState& line = lines_[startLineIndex + insertIndex];
        line = LineState();
        line.lineId = allocateLineId();
        line.text = replacementLines.at(insertIndex);
    }
    resequenceLineMetadata(startLineIndex);

    ParseState currentState;
    if (startLineIndex > 0) {
        currentState = lines_.at(startLineIndex - 1).endState;
    } else {
        currentState.second = firstSeconds;
        currentState.bpm = kDefaultBpm;
        currentState.beats = kDefaultBeats;
        currentState.subdivisionIndex = 0;
        applyInitialTimingMetadata(
            &currentState.meterNumerator,
            &currentState.meterDenominator,
            timingMetadata);
        currentState.currentMeasureStartSecond = firstSeconds;
    }

    const int guaranteedReparseEnd = qMin(lines_.size() - 1, startLineIndex + replacementLines.size() - 1);
    for (int index = startLineIndex; index < lines_.size(); ++index) {
        LineState& line = lines_[index];
        const ParseState oldStartState = line.startState;
        const ParseState oldEndState = line.endState;
        const double secondShift = currentState.second - oldStartState.second;
        const double measureShift =
            currentState.currentMeasureStartSecond - oldStartState.currentMeasureStartSecond;
        const bool mustReparse = index <= guaranteedReparseEnd
            || qAbs(currentState.bpm - oldStartState.bpm) > kTimelineEpsilon
            || currentState.beats != oldStartState.beats
            || currentState.subdivisionIndex != oldStartState.subdivisionIndex
            || currentState.meterNumerator != oldStartState.meterNumerator
            || currentState.meterDenominator != oldStartState.meterDenominator
            || currentState.slotHasNote != oldStartState.slotHasNote
            || qAbs(currentState.hsMultiplier - oldStartState.hsMultiplier) > kTimelineEpsilon
            || qAbs(secondShift - measureShift) > kTimelineEpsilon;

        if (mustReparse) {
            parseLine(&line, currentState);
        } else {
            shiftLineTiming(&line, secondShift);
            line.startState = currentState;
            line.endState.bpm = oldEndState.bpm;
            line.endState.beats = oldEndState.beats;
            line.endState.subdivisionIndex = oldEndState.subdivisionIndex;
            line.endState.meterNumerator = oldEndState.meterNumerator;
            line.endState.meterDenominator = oldEndState.meterDenominator;
        }

        currentState = line.endState;
        if (index > guaranteedReparseEnd && parseStatesEqual(line.endState, oldEndState)) {
            break;
        }
    }

    rebuildSlideDerivedFlags();
    rebuildAnchorLineIndices();
    rebuildFollowSelectionSpans();
    rebuildSnapshotDuration();
    sourceText_ = text;
    firstSeconds_ = firstSeconds;
    timingMetadata_ = timingMetadata;
    return true;
}

const Snapshot& Model::snapshot() const
{
    return snapshot_;
}

double Model::timelineSecondForCursor(int lineNumber, int col) const
{
    double second = 0.0;
    resolvePreviousCursorAnchorForTextPosition(lineNumber, col, nullptr, nullptr, &second);
    return second;
}

bool Model::resolveTimelineSecondForCursor(int lineNumber, int col, double* second) const
{
    return resolvePreviousCursorAnchorForTextPosition(lineNumber, col, nullptr, nullptr, second);
}

ExportRange Model::resolveExportRangeForSelection(
    const QTextDocument* document,
    int selectionStart,
    int selectionEnd,
    double tapFlowSpeed,
    double touchFlowSpeed) const
{
    if (document == nullptr) {
        return ExportRange();
    }
    return resolveExportRangeForSelection(
        document->toPlainText(), selectionStart, selectionEnd, tapFlowSpeed, touchFlowSpeed);
}

ExportRange Model::resolveExportRangeForSelection(
    const QString& text,
    int selectionStart,
    int selectionEnd,
    double tapFlowSpeed,
    double touchFlowSpeed) const
{
    ExportRange result;
    if (selectionStart == selectionEnd && text.contains(u"@start", Qt::CaseInsensitive)) {
        const auto marked = alpha::exportRange(SimaiParser::parseForTimeline(text, timingMetadata_), firstSeconds_);
        result.resolved = marked.valid();
        result.startSecond = marked.start;
        result.endSecond = marked.end;
        return result;
    }
    if (selectionEnd <= selectionStart || lines_.isEmpty()) {
        return result;
    }

    const int textLength = text.size();
    int start = qBound(0, selectionStart, textLength);
    int end = qBound(start, selectionEnd, textLength);
    if (end <= start) {
        return result;
    }

    // A range is an object range, not an arbitrary character range. Expand both
    // edges to the surrounding comma-delimited object. Bracketed durations and
    // chained slides contain no commas, so `1-5-3-8[8:1]` remains one object.
    // Commas in an Alpha command are arguments, never slot boundaries.
    const QString slotsText = alpha::maskCommands(text);
    while (start > 0 && slotsText.at(start - 1) != QLatin1Char(',')
        && slotsText.at(start - 1) != QLatin1Char('\n')) {
        --start;
    }
    while (start < end && start < textLength && text.at(start).isSpace()
        && text.at(start) != QLatin1Char('\n')) {
        ++start;
    }
    while (end < textLength && slotsText.at(end) != QLatin1Char(',')
        && slotsText.at(end) != QLatin1Char('\n')) {
        ++end;
    }
    if (end < textLength && text.at(end) == QLatin1Char(',')) {
        ++end;
    }

    double firstSecond = std::numeric_limits<double>::infinity();
    double lastSecond = 0.0;
    bool hasNote = false;
    bool hasSelectedBeat = false;
    const auto onsets = selectionOnsets(text, timingMetadata_, firstSeconds_, tapFlowSpeed, touchFlowSpeed);
    double firstVisibleSecond = std::numeric_limits<double>::infinity();
    double previousVisualEndSecond = -std::numeric_limits<double>::infinity();
    double nextVisibleNoteSecond = std::numeric_limits<double>::infinity();
    constexpr double kSelectionExportFrameGuardSeconds = 1.0 / 60.0;
    const auto approachLeadInSeconds = [](double flowSpeed, bool includeSlideTrack) {
        // Unlike the user-facing flow-speed control, effective preview speed
        // includes HS and is intentionally not clamped to the control's max.
        const double safeFlowSpeed = qMax(0.0001, qAbs(flowSpeed));
        const double frames = miacode::preview_gameplay::kPreviewTimingBaseFrames
            + miacode::preview_gameplay::kPreviewTimingFlowFramesNumerator / safeFlowSpeed;
        const double noteLeadInFrames = frames * 2.0;
        const double slideTrackLeadInFrames = frames + 2.0;
        return miacode::preview_gameplay::previewTimingSecondsFromFramesAt120Fps(
            includeSlideTrack ? qMax(noteLeadInFrames, slideTrackLeadInFrames) : noteLeadInFrames);
    };
    for (const LineState& line : lines_) {
        for (int beatIndex = 0; beatIndex < line.render.beats.size(); ++beatIndex) {
            const Beat& beat = line.render.beats.at(beatIndex);
            // Beat sourceCol is the one-based source column of the comma.
            const int commaPosition = line.startPosition + qMax(0, beat.sourceCol - 1);
            if (commaPosition >= start && commaPosition < end) {
                hasSelectedBeat = true;
                // A beat ending with a note is already covered by that note's
                // body/effect end below. Only an explicitly selected empty beat
                // contributes the following comma interval. Otherwise the
                // delimiter after a selected note would incorrectly move the
                // export end to the next beat.
                const int previousCommaPosition = beatIndex > 0
                    ? line.startPosition + qMax(0, line.render.beats.at(beatIndex - 1).sourceCol - 1)
                    : line.startPosition;
                const double beatSecond = absoluteSecond(line.render, beat.secondOffset);
                const bool beatHasNote = std::any_of(
                    line.render.notes.cbegin(),
                    line.render.notes.cend(),
                    [&](const Note& note) {
                        const int notePosition = line.startPosition + qMax(0, note.sourceCol - 1);
                        const bool afterPreviousComma = beatIndex > 0
                            ? notePosition > previousCommaPosition
                            : notePosition >= line.startPosition;
                        return afterPreviousComma
                            && notePosition < commaPosition
                            && qAbs(absoluteSecond(line.render, note.secondOffset) - beatSecond)
                                <= kTimelineEpsilon;
                    });
                if (!beatHasNote) {
                    const double nextBeatSecond = beatIndex + 1 < line.render.beats.size()
                        ? absoluteSecond(line.render, line.render.beats.at(beatIndex + 1).secondOffset)
                        : line.render.endSecond;
                    lastSecond = qMax(lastSecond, nextBeatSecond);
                }
            }
        }
        for (const Note& note : line.render.notes) {
            const int notePosition = line.startPosition + qMax(0, note.sourceCol - 1);
            const double noteStart = absoluteSecond(line.render, note.secondOffset);
            const bool touchLike = note.kind == NoteKind::Touch
                || note.kind == NoteKind::TouchHold;
            const bool slideLike = note.kind == NoteKind::Slide
                || note.kind == NoteKind::Wifi;
            const double baseFlowSpeed = touchLike ? touchFlowSpeed : tapFlowSpeed;
            const double flowSpeed = baseFlowSpeed * note.hsMultiplier;
            const auto fallback = noteStart - approachLeadInSeconds(qAbs(flowSpeed), slideLike);
            const double noteVisibleStart = onsets.isEmpty() ? fallback
                : onsets.value(locationId(line.render, note), fallback);
            if (notePosition < start || notePosition >= end) {
                if (notePosition < start) {
                    previousVisualEndSecond = qMax(
                        previousVisualEndSecond,
                        noteBodyEndSecond(line.render, note, false));
                } else {
                    nextVisibleNoteSecond = qMin(nextVisibleNoteSecond, noteVisibleStart);
                }
                continue;
            }
            firstSecond = qMin(firstSecond, noteStart);
            firstVisibleSecond = qMin(
                firstVisibleSecond,
                noteVisibleStart);
            lastSecond = qMax(lastSecond, noteExportVisualEndSecond(line.render, note, true));
            hasNote = true;
        }
    }
    if (!hasNote && !hasSelectedBeat) {
        return result;
    }
    if (!hasNote) {
        firstSecond = lastSecond;
    }
    if (!qIsFinite(firstSecond) || lastSecond < firstSecond) {
        return result;
    }

    result.startPosition = start;
    result.endPositionExclusive = end;
    // The exported interval begins when the first selected object is still
    // outside the playfield. Clamp only at chart zero because the export
    // dialog and media timeline cannot represent negative chart seconds.
    result.startSecond = qMax(0.0, qMin(firstSecond, firstVisibleSecond));
    if (qIsFinite(previousVisualEndSecond)) {
        // The body-end helper already describes the last frame in which the
        // earlier object can remain on the playfield. Starting at that exact
        // frame boundary avoids pushing the selected object to its judgement
        // time when the two objects are adjacent. Slide/wifi tracks are
        // intentionally excluded by the body helper, while the slide head
        // itself remains part of the boundary.
        result.startSecond = qMax(result.startSecond, previousVisualEndSecond);
    }
    // Leave one frame after the final selected visual/effect state. Several
    // render paths intentionally use an inclusive end comparison, so ending
    // exactly at the reported tail can still leave the last frame visible.
    lastSecond += kSelectionExportFrameGuardSeconds;
    // Empty comma runs after the selected object are safe to include. They
    // provide a little PV/effect breathing room, but stop at the next object's
    // pre-render time and never exceed one second of additional chart time.
    const double safeCommaTailEnd = lastSecond + 1.0;
    if (qIsFinite(nextVisibleNoteSecond)) {
        const double safeNextNoteEnd = nextVisibleNoteSecond - kSelectionExportFrameGuardSeconds;
        if (safeNextNoteEnd > lastSecond) {
            lastSecond = qMin(safeCommaTailEnd, safeNextNoteEnd);
        }
    } else {
        lastSecond = safeCommaTailEnd;
    }
    result.endSecond = qMax(result.startSecond, lastSecond);
    result.resolved = result.endSecond > result.startSecond;
    return result;
}

bool Model::resolveTimelineNavigateCursor(double second, int* line, int* col, double* cursorSecond) const
{
    if (resolvePreviousCursorAnchorForSecond(second, line, col, cursorSecond)) {
        return true;
    }

    if (line != nullptr) {
        *line = 1;
    }
    if (col != nullptr) {
        *col = 1;
    }
    if (cursorSecond != nullptr) {
        *cursorSecond = 0.0;
    }
    return false;
}

bool Model::resolveNearestTimelineNote(double second, int lane, int* line, int* col, double* noteSecond) const
{
    if (linesWithNotes_.isEmpty()) {
        return false;
    }

    struct Candidate {
        bool found = false;
        int line = 1;
        int col = 1;
        double second = 0.0;
        double delta = 0.0;
    };

    const auto inspectLine = [second](const LineState& lineState, int laneFilter, Candidate* best) {
        if (best == nullptr || lineState.render.notes.isEmpty()) {
            return;
        }
        for (const Note& note : lineState.render.notes) {
            if (laneFilter >= 1 && note.lane != laneFilter) {
                continue;
            }
            const double noteSecond = absoluteSecond(lineState.render, note.secondOffset);
            const double delta = qAbs(noteSecond - second);
            if (!best->found
                || delta + kTimelineEpsilon < best->delta
                || (qAbs(delta - best->delta) <= kTimelineEpsilon
                    && (lineState.lineNumber < best->line
                        || (lineState.lineNumber == best->line && note.sourceCol < best->col)))) {
                best->found = true;
                best->line = lineState.lineNumber;
                best->col = note.sourceCol;
                best->second = noteSecond;
                best->delta = delta;
            }
        }
    };

    const auto findCandidate = [&](int laneFilter) -> Candidate {
        Candidate best;
        if (sourceText_.contains(u"@{") || sourceText_.contains(u"@*")) {
            // Independent streams overlap, so the line end times no
            // longer form the ordered intervals used by the binary search.
            for (const int index : linesWithNotes_) inspectLine(lines_.at(index), laneFilter, &best);
            return best;
        }
        int right = static_cast<int>(std::lower_bound(
                        linesWithNotes_.cbegin(),
                        linesWithNotes_.cend(),
                        second,
                        [this](int lineIndex, double targetSecond) {
                            return lines_.at(lineIndex).lastNoteSecond < targetSecond;
                        })
                        - linesWithNotes_.cbegin());
        int left = right - 1;
        while (left >= 0 || right < linesWithNotes_.size()) {
            double leftMinDelta = std::numeric_limits<double>::infinity();
            double rightMinDelta = std::numeric_limits<double>::infinity();
            if (left >= 0) {
                const LineState& lineState = lines_.at(linesWithNotes_.at(left));
                if (second < lineState.firstNoteSecond) {
                    leftMinDelta = lineState.firstNoteSecond - second;
                } else if (second > lineState.lastNoteSecond) {
                    leftMinDelta = second - lineState.lastNoteSecond;
                } else {
                    leftMinDelta = 0.0;
                }
            }
            if (right < linesWithNotes_.size()) {
                const LineState& lineState = lines_.at(linesWithNotes_.at(right));
                if (second < lineState.firstNoteSecond) {
                    rightMinDelta = lineState.firstNoteSecond - second;
                } else if (second > lineState.lastNoteSecond) {
                    rightMinDelta = second - lineState.lastNoteSecond;
                } else {
                    rightMinDelta = 0.0;
                }
            }
            if (best.found && leftMinDelta > best.delta + kTimelineEpsilon && rightMinDelta > best.delta + kTimelineEpsilon) {
                break;
            }

            if (rightMinDelta <= leftMinDelta) {
                if (right < linesWithNotes_.size()) {
                    inspectLine(lines_.at(linesWithNotes_.at(right)), laneFilter, &best);
                    ++right;
                } else {
                    inspectLine(lines_.at(linesWithNotes_.at(left)), laneFilter, &best);
                    --left;
                }
            } else {
                inspectLine(lines_.at(linesWithNotes_.at(left)), laneFilter, &best);
                --left;
            }
        }
        return best;
    };

    Candidate best = (lane >= 1) ? findCandidate(lane) : Candidate();
    if (!best.found) {
        best = findCandidate(-1);
    }
    if (!best.found) {
        return false;
    }

    if (line != nullptr) {
        *line = best.line;
    }
    if (col != nullptr) {
        *col = best.col;
    }
    if (noteSecond != nullptr) {
        *noteSecond = best.second;
    }
    return true;
}

bool Model::resolvePreviewFollowSelectionRange(int line, int anchorCol, int* startCol, int* endCol) const
{
    if (startCol != nullptr) {
        *startCol = qMax(1, anchorCol);
    }
    if (endCol != nullptr) {
        *endCol = qMax(1, anchorCol);
    }

    if (line < 1 || line > lines_.size()) {
        return false;
    }

    const LineState& lineState = lines_.at(line - 1);
    const auto followRangeIt = std::lower_bound(
        lineState.cursorCache.followSelectionRanges.cbegin(),
        lineState.cursorCache.followSelectionRanges.cend(),
        anchorCol,
        [](const LineCursorCache::FollowSelectionRange& range, int value) {
            return range.anchorCol < value;
        });
    if (followRangeIt != lineState.cursorCache.followSelectionRanges.cend()
        && followRangeIt->anchorCol == anchorCol) {
        if (startCol != nullptr) {
            *startCol = followRangeIt->startCol;
        }
        if (endCol != nullptr) {
            *endCol = followRangeIt->endCol;
        }
        return true;
    }

    trimFollowSelectionSegment(lineState.text, anchorCol, startCol, endCol);
    return true;
}

bool Model::resolvePreviewFollowCursor(
    double second,
    int* line,
    int* col,
    double* noteSecond) const
{
    FollowBinding binding;
    if (resolvePreviewFollowBinding(second, &binding)) {
        if (line != nullptr) {
            *line = binding.anchorLine;
        }
        if (col != nullptr) {
            *col = binding.anchorCol;
        }
        if (noteSecond != nullptr) {
            *noteSecond = binding.anchorSecond;
        }
        return true;
    }

    if (line != nullptr) {
        *line = 1;
    }
    if (col != nullptr) {
        *col = 1;
    }
    if (noteSecond != nullptr) {
        *noteSecond = 0.0;
    }
    return false;
}

bool Model::resolvePreviewFollowSpan(
    double second,
    FollowSpan* span,
    double* anchorSecond) const
{
    if (span != nullptr) {
        *span = FollowSpan();
    }

    FollowBinding binding;
    if (!resolvePreviewFollowBinding(second, &binding)) {
        if (anchorSecond != nullptr) {
            *anchorSecond = 0.0;
        }
        return false;
    }

    if (anchorSecond != nullptr) {
        *anchorSecond = binding.anchorSecond;
    }
    if (span != nullptr) {
        *span = binding.span;
    }
    return binding.resolved;
}

bool Model::resolvePreviewFollowBinding(double second, FollowBinding* binding) const
{
    if (binding != nullptr) {
        *binding = FollowBinding();
    }
    if (previewFollowBindings_.isEmpty()) {
        return false;
    }

    const double targetSecond = qMax(0.0, second);
    const auto endIt = std::upper_bound(
        previewFollowBindings_.cbegin(),
        previewFollowBindings_.cend(),
        targetSecond + kTimelineEpsilon,
        [](double target, const FollowBinding& entry) {
            return target < entry.startSecond;
        });
    if (endIt == previewFollowBindings_.cbegin()) {
        return false;
    }

    const FollowBinding& candidate = *std::prev(endIt);
    if (qIsFinite(candidate.endSecondExclusive)
        && targetSecond + kTimelineEpsilon >= candidate.endSecondExclusive) {
        return false;
    }
    if (binding != nullptr) {
        *binding = candidate;
    }
    return candidate.resolved;
}

bool Model::resolvePreviewFollowSelection(
    double second,
    int* line,
    int* startCol,
    int* endCol,
    double* anchorSecond) const
{
    int resolvedLine = 1;
    int anchorCol = 1;
    if (!resolvePreviewFollowCursor(second, &resolvedLine, &anchorCol, anchorSecond)) {
        if (line != nullptr) {
            *line = 1;
        }
        if (startCol != nullptr) {
            *startCol = 1;
        }
        if (endCol != nullptr) {
            *endCol = 1;
        }
        return false;
    }

    int resolvedStartCol = anchorCol;
    int resolvedEndCol = anchorCol;
    resolvePreviewFollowSelectionRange(resolvedLine, anchorCol, &resolvedStartCol, &resolvedEndCol);
    if (line != nullptr) {
        *line = resolvedLine;
    }
    if (startCol != nullptr) {
        *startCol = resolvedStartCol;
    }
    if (endCol != nullptr) {
        *endCol = resolvedEndCol;
    }
    return true;
}

bool Model::rebuildFromLineTexts(
    const QVector<QString>& lines,
    double firstSeconds,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    clear();
    if (lines.isEmpty()) {
        return true;
    }

    lines_.reserve(lines.size());
    ParseState state;
    state.second = firstSeconds;
    state.bpm = kDefaultBpm;
    state.beats = kDefaultBeats;
    state.subdivisionIndex = 0;
    applyInitialTimingMetadata(&state.meterNumerator, &state.meterDenominator, timingMetadata);
    state.currentMeasureStartSecond = firstSeconds;
    int startPosition = 0;
    for (int index = 0; index < lines.size(); ++index) {
        LineState line;
        line.lineId = allocateLineId();
        line.lineNumber = index + 1;
        line.startPosition = startPosition;
        line.text = lines.at(index);
        parseLine(&line, state);
        state = line.endState;
        startPosition += line.text.size() + 1;
        lines_.append(line);
    }

    rebuildSlideDerivedFlags();
    rebuildAnchorLineIndices();
    rebuildFollowSelectionSpans();
    rebuildSnapshotDuration();
    return true;
}

int Model::lineIndexForStoredPosition(int position) const
{
    if (lines_.isEmpty()) {
        return 0;
    }
    const int boundedPosition = qMax(0, position);
    auto it = std::upper_bound(
        lines_.cbegin(),
        lines_.cend(),
        boundedPosition,
        [](int storedPosition, const LineState& lineState) { return storedPosition < lineState.startPosition; });
    if (it == lines_.cbegin()) {
        return 0;
    }
    return static_cast<int>(std::distance(lines_.cbegin(), std::prev(it)));
}

int Model::allocateLineId()
{
    return nextLineId_++;
}

bool Model::parseStatesEqual(const ParseState& a, const ParseState& b)
{
    return qAbs(a.second - b.second) <= kTimelineEpsilon
        && qAbs(a.bpm - b.bpm) <= kTimelineEpsilon
        && a.beats == b.beats
        && a.subdivisionIndex == b.subdivisionIndex
        && a.meterNumerator == b.meterNumerator
        && a.meterDenominator == b.meterDenominator
        && qAbs(a.currentMeasureStartSecond - b.currentMeasureStartSecond) <= kTimelineEpsilon
        && a.slotHasNote == b.slotHasNote
        && qAbs(a.hsMultiplier - b.hsMultiplier) <= kTimelineEpsilon
        && a.initialMeasureLineEmitted == b.initialMeasureLineEmitted;
}

}  // namespace miacode::timeline::model
