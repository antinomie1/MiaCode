// Adapted from MajdataViewAlpha's KaraokeTimeline and NoteTextRanges
// (GPL-3.0). MiaCode already supplies source columns and timed slide joints.
#include "editor/PlaybackFillTimeline.h"

#include "core/chart/alpha/AlphaSyntax.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace miacode::editor {
namespace {

using Color = PlaybackFillColor;
constexpr double flashSeconds = .06;
constexpr double lingerSeconds = .5;

bool isSlide(const TimelineNoteMarker& note)
{
    return note.type == u"slide" || note.type == u"wifi" || note.borrowedPath;
}

Color headColor(const TimelineNoteMarker& note)
{
    const bool star = note.type == u"slide" || note.type == u"wifi";
    if (star ? note.headMine : note.isMine) return Color::Mine;
    if (star ? note.headBreak : note.isBreak) return Color::Break;
    if (star ? note.headEach : note.isEach) return Color::Each;
    if (note.type == u"touch" || note.type == u"touch_hold" || note.type == u"noise")
        return Color::Touch;
    return Color::Tap;
}

Color trailColor(const TimelineNoteMarker& note)
{
    if (note.trackMine) return Color::Mine;
    if (note.trackBreak) return Color::Break;
    return note.slideEach ? Color::Each : Color::Slide;
}

// The parser has identified the note. Only measure the spelling from its
// source position, stopping before any command, comment or next branch.
int endOfPiece(QStringView text, int start)
{
    int i = start;
    while (i < text.size()) {
        const auto c = text.at(i);
        if (c == u'~') {
            const int close = alpha::decorationEnd(text, i);
            if (close < 0) break;
            i = close + 1;
            continue;
        }
        if (c.isSpace() || c == u',' || c == u'/' || c == u'`' || c == u'*' || c == u'|'
            || c == u'{' || c == u'(' || (c == u'<' && alpha::startsCommand(text, i))
            || (c == u'@' && (text.mid(i, 2) == u"@*" || text.mid(i, 2) == u"@{"))) break;
        ++i;
    }
    return i;
}

int afterModifiers(QStringView text, int i, int end, QStringView flags)
{
    while (i < end) {
        if (flags.contains(text.at(i))) {
            ++i;
        } else if (text.at(i) == u'~') {
            const int close = alpha::decorationEnd(text, i);
            if (close < 0 || close >= end) break;
            i = close + 1;
        } else {
            break;
        }
    }
    return i;
}

}  // namespace

double PlaybackFillSpan::progress(double second) const
{
    if (second < fillStart) return 0;
    if (fillEnd <= fillStart) return 1;
    return std::clamp((second - fillStart) / (fillEnd - fillStart), 0., 1.);
}

double PlaybackFillSpan::opacity(double second) const
{
    return std::clamp((noteEnd + lingerSeconds - second) / (lingerSeconds - flashSeconds), 0., 1.);
}

PlaybackFillTimeline::PlaybackFillTimeline(QStringView chart, const QVector<TimelineNoteMarker>& markers)
{
    if (markers.isEmpty()) return;
    QVector<int> lineStarts{0};
    for (int i = 0; i < chart.size(); ++i)
        if (chart.at(i) == u'\n') lineStarts.append(i + 1);

    // The parser sorts equal beats by lane. Restore writing order so a
    // synthetic Touch head and all '*' branches can use one source anchor.
    QVector<const TimelineNoteMarker*> ordered(markers.size(), nullptr);
    for (const auto& marker : markers) {
        if (marker.parseOrder >= 0 && marker.parseOrder < ordered.size())
            ordered[marker.parseOrder] = &marker;
    }
    spans_.reserve(markers.size());
    int lastAnchor = -1;
    int lastEnd = 0;
    for (int n = 0; n < ordered.size(); ++n) {
        const auto* head = ordered.at(n);
        if (!head || head->sourceLine < 1 || head->sourceLine > lineStarts.size() || head->sourceCol < 1) continue;
        const int anchor = lineStarts.at(head->sourceLine - 1) + head->sourceCol - 1;
        if (anchor < 0 || anchor >= chart.size()) continue;
        const auto* note = head;
        if (head->type == u"touch" && n + 1 < ordered.size()) {
            const auto* next = ordered.at(n + 1);
            if (next && next->touchSlide && next->sourceLine == head->sourceLine
                && next->sourceCol == head->sourceCol) {
                note = next;
                ++n;
            }
        }

        Entry span;
        span.slide = isSlide(*note);
        const bool branch = span.slide && anchor == lastAnchor;
        span.begin = branch ? lastEnd + 1 : anchor;
        // A cluster such as 13 already has one marker per digit.
        const bool compact = !span.slide && note->type == u"tap"
            && anchor + 1 < chart.size() && chart.at(anchor + 1).isDigit();
        span.end = compact ? anchor + 1 : endOfPiece(chart, span.begin);
        lastAnchor = anchor;
        lastEnd = span.end;
        if (span.end <= span.begin) continue;
        span.headColor = headColor(*head);
        span.bodyColor = span.slide ? trailColor(*note) : span.headColor;
        span.start = note->second;
        span.fillStart = span.slide ? note->slideTraceSecond : span.start;
        const bool instant = !span.slide && (note->type == u"tap" || note->type == u"touch");
        span.fillEnd = span.noteEnd = instant ? span.start : std::max(span.start, note->endSecond);
        if (!std::isfinite(span.start) || !std::isfinite(span.fillStart) || !std::isfinite(span.fillEnd)) continue;
        span.headEnd = instant ? span.end : span.begin;
        if (span.slide && !note->borrowedPath && !branch && (head != note || note->hasHeadStar)) {
            int pos = span.begin + 1;
            if (pos < span.end && chart.at(span.begin).isLetter() && chart.at(pos).isDigit()) ++pos;
            span.headEnd = afterModifiers(chart, pos, span.end, u"bxmfd@$");
            if (span.headColor == Color::Tap) span.headColor = span.bodyColor;
        }

        // Preserve one continuous fill for a shared duration. Explicit
        // brackets split at the exact joint used by the preview renderer.
        const auto& joints = note->slideSegmentShootSeconds;
        if (span.slide && !note->borrowedPath && joints.size() > 1) {
            int segment = 0;
            for (int i = span.headEnd; i + 1 < span.end && segment + 1 < joints.size(); ++i) {
                if (chart.at(i) == u'~') {
                    const int close = alpha::decorationEnd(chart, i);
                    if (close < 0) break;
                    i = close;
                } else if (chart.at(i) == u']') {
                    const int next = afterModifiers(chart, i + 1, span.end, u"bm");
                    if (next == span.end) break; // e.g. a shared duration followed by a track skin
                    auto piece = span;
                    piece.end = next;
                    piece.fillEnd = joints.at(++segment);
                    spans_.append(piece);
                    span.fillStart = piece.fillEnd;
                    span.begin = span.headEnd = piece.end;
                    i = next - 1;
                }
            }
        }
        spans_.append(span);
    }
    const auto byStart = [](const Entry& a, const Entry& b) { return a.start < b.start; };
    if (!std::is_sorted(spans_.cbegin(), spans_.cend(), byStart))
        std::stable_sort(spans_.begin(), spans_.end(), byStart);
    indexRange(0, spans_.size());
}

// Implicit interval tree. One long hold must not cause every intervening
// note to be inspected on every frame, including after a backwards seek.
double PlaybackFillTimeline::indexRange(int first, int end)
{
    if (first >= end) return -std::numeric_limits<double>::infinity();
    const int mid = first + (end - first) / 2;
    auto& span = spans_[mid];
    span.latestEnd = std::max({span.noteEnd + lingerSeconds,
                               indexRange(first, mid), indexRange(mid + 1, end)});
    return span.latestEnd;
}

void PlaybackFillTimeline::collect(int first, int end, double second, QVector<int>& result) const
{
    if (first >= end) return;
    const int mid = first + (end - first) / 2;
    const auto& span = spans_.at(mid);
    if (span.latestEnd <= second) return;
    collect(first, mid, second, result);
    if (span.start > second) return;
    if (span.noteEnd + lingerSeconds > second) result.append(mid);
    collect(mid + 1, end, second, result);
}

void PlaybackFillTimeline::activeAt(double second, QVector<int>& result) const
{
    result.clear();
    if (std::isfinite(second)) collect(0, spans_.size(), second, result);
}

}  // namespace miacode::editor
