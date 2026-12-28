#include "editor/TouchPadAuthoringEdit.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace miacode::editor {
namespace {

const ChartAuthoringSlot* containingSlot(const QVector<ChartAuthoringSlot>& timeline, int position)
{
    // A stream occupies source space inside a main-stream beat. Prefer the
    // innermost slot even when the two clocks happen to show the same time.
    const ChartAuthoringSlot* match = nullptr;
    for (const auto& slot : timeline) {
        if (position >= slot.start && position <= slot.end && (!match || slot.stream > match->stream))
            match = &slot;
    }
    return match;
}

const ChartAuthoringSlot* nearestSlot(const QVector<ChartAuthoringSlot>& timeline, int cursor, double second)
{
    const auto* current = containingSlot(timeline, cursor);
    const int preferredStream = current ? current->stream : 0;
    const auto rank = [&](const ChartAuthoringSlot& slot) {
        return std::tuple{std::round(std::abs(slot.second - second) * 1e6),
                          slot.stream != preferredStream, slot.second, slot.stream};
    };
    const ChartAuthoringSlot* nearest = nullptr;
    for (const auto& slot : timeline) {
        // A final comma is followed by an editable caret position, not one
        // more beat. A new chart with no commas still needs a first note.
        if (!slot.terminated && slot.items.isEmpty()) continue;
        if (!nearest || rank(slot) < rank(*nearest)) nearest = &slot;
    }
    if (nearest) return nearest;
    return current ? current : (timeline.isEmpty() ? nullptr : &timeline.last());
}

bool isLane(QChar c)
{
    return c >= u'1' && c <= u'8';
}

bool isPad(const QString& pad)
{
    return (pad.size() == 1 && (isLane(pad.front()) || pad == u"C"))
        || (pad.size() == 2 && QStringView(u"ABDE").contains(pad.front()) && isLane(pad.back()));
}

bool isVariant(const TimelineNoteMarker& marker, const QString& pad)
{
    if (isLane(pad.front())) {
        return (marker.type == u"tap" || marker.type == u"hold") && !marker.dZone
            && marker.lane == pad.front().digitValue();
    }
    return (marker.type == u"touch" || marker.type == u"touch_hold") && marker.touchPad == pad;
}

QString nextVariant(const QString& raw, const QString& pad)
{
    if (!raw.startsWith(pad)) return {};
    // Keep all modifiers the click does not own (including inherited images,
    // which may themselves contain 'h', 'b', a slash or a bracketed path).
    QString base = pad;
    QString duration = QStringLiteral("[8:1]");
    QString decorations;
    for (int i = pad.size(); i < raw.size(); ++i) {
        const auto c = raw.at(i);
        if (c == u'~') {
            const int end = alpha::decorationEnd(raw, i);
            if (end < 0) return {};
            // A custom radius must still immediately follow the pad.
            const auto annotation = raw.mid(i, end - i + 1);
            bool numeric = false;
            (void)QStringView(annotation).mid(2, annotation.size() - 3).toDouble(&numeric);
            if (numeric) base += annotation;
            else decorations += annotation;
            i = end;
        } else if (c == u'[') {
            const int end = raw.indexOf(u']', i);
            if (end < 0) return {};
            duration = raw.mid(i, end - i + 1);
            i = end;
        } else if (c.toLower() != u'h' && c.toLower() != u'b') {
            // Skip slides and D keys before invoking any path construction.
            if (!QStringView(u"xfm$").contains(c.toLower())
                && !(pad == u"C" && i == 1 && (c == u'1' || c == u'2'))) return {};
            base += c;
        }
    }

    const auto parsed = SimaiParser::validateSyntax(raw + QStringLiteral(",E"));
    if (!parsed.ok || parsed.noteMarkers.size() != 1) return {};
    const auto& marker = parsed.noteMarkers.first();
    if (!isVariant(marker, pad)) return {};
    const bool hold = marker.type == u"hold" || marker.type == u"touch_hold";
    const int current = int(hold) + 2 * int(marker.isBreak);

    for (int step = 1; step < 4; ++step) {
        const int variant = (current + step) % 4;
        QString candidate = base;
        if (variant & 1) candidate += u'h';
        if (variant & 2) candidate += u'b';
        if (variant & 1) candidate += duration;
        candidate += decorations;
        // A forced star, for example, cannot be a hold. Skip just that state.
        const auto next = SimaiParser::validateSyntax(candidate + QStringLiteral(",E"));
        if (next.ok && next.noteMarkers.size() == 1 && isVariant(next.noteMarkers.first(), pad))
            return candidate;
    }
    return raw;
}

} // namespace

ChartAuthoringSlot chartSlotAtCursor(const QString& text, int cursorPosition)
{
    const auto timeline = SimaiParser::authoringSlots(text);
    const auto* slot = containingSlot(timeline, qBound(0, cursorPosition, text.size()));
    return slot ? *slot : ChartAuthoringSlot{};
}

TouchPadAuthoringEditPlan planVisualNoteAuthoringEdit(
    const QString& text, int cursorPosition, const QString& pad, double chartSecond)
{
    if (!isPad(pad) || !std::isfinite(chartSecond)) return {};
    const auto timeline = SimaiParser::authoringSlots(text);
    const auto* slot = nearestSlot(timeline, cursorPosition, chartSecond);
    if (!slot || !slot->valid() || !std::isfinite(slot->second)) return {};

    int insert = slot->notePosition;
    for (const auto& item : slot->items) {
        if (item.delayed) break;
        insert = item.start + item.length;
        const auto raw = text.mid(item.start, item.length);
        if (raw.size() > 1 && isLane(pad.front()) && std::all_of(raw.cbegin(), raw.cend(), isLane)) {
            // A packed each (e.g. 123) only needs separators around the member
            // becoming a hold. Preserve the rest of this slot byte for byte.
            const int index = raw.indexOf(pad);
            if (index < 0) continue;
            QString replacement = pad + QStringLiteral("h[8:1]");
            if (index > 0) replacement.prepend(u'/');
            if (index + 1 < raw.size()) replacement.append(u'/');
            return {slot->notePosition, item.start + index, 1, replacement, true};
        }
        const auto next = nextVariant(raw, pad);
        if (next.isEmpty()) continue;
        return {slot->notePosition, item.start, item.length, next, next != raw};
    }

    QString addition = pad;
    if (!slot->items.isEmpty()) {
        addition.prepend(u'/');
    } else {
        // An adjacent lane number would extend a meter's denominator (@3/41).
        if (insert > 0 && isLane(pad.front()) && text.at(insert - 1).isDigit()) addition.prepend(u' ');
        if (!slot->terminated) addition.append(u',');
    }
    return {slot->notePosition, insert, 0, addition, true};
}

} // namespace miacode::editor
