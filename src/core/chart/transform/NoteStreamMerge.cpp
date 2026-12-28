// Based on MajdataViewAlpha/MajdataEdit/Editor/NoteStreamMerger.cs (GPL-3.0).
#include "core/chart/transform/NoteStreamMerge.h"

#include "core/chart/alpha/AlphaSource.h"
#include "core/chart/alpha/AlphaSyntax.h"
#include "core/chart/parser/SimaiParser.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <tuple>
#include <utility>

namespace miacode::chart_transform {
namespace {

constexpr int kMaxSubdivision = 3072;
constexpr int kMaxSlots = 200000;
constexpr double kTimeEpsilon = 1e-7;
using Failure = StreamMergeFailure;

const alpha::Region* selectedStream(const alpha::Source& source, int anchor, int position)
{
    const auto [start, end] = std::minmax(anchor, position);
    for (const auto& region : source.regions) {
        if (region.start > start) break;
        if (region.kind != alpha::RegionKind::Stream || end > region.end) continue;
        // The caret at EOL belongs to a one-line stream. Just after *@
        // it is already back on the main clock.
        if (start < region.end || region.end == region.contentEnd) return &region;
    }
    return nullptr;
}

struct Cell {
    QString lead;
    QString controls;
    QString notes;
    double second = 0;
    double bpm = 120;
    int division = 4;
    bool setsBpm = false;
    bool comma = false;

    bool hasEvent() const { return !controls.isEmpty() || !notes.isEmpty(); }
};

// Split only at actual time separators. Keep quoted commands, note
// decorations, and any intervening streams as source text.
struct Reader {
    const QString& text;
    const QVector<alpha::Region>& regions;
    int cursor = 0;
    int regionIndex = 0;
    double second = 0;
    double bpm = 120;
    int division = 4;

    bool read(int limit, Cell& cell)
    {
        cell.second = second;
        while (cursor < limit) {
            const QChar c = text.at(cursor);
            auto& current = !cell.notes.isEmpty() ? cell.notes
                : !cell.controls.isEmpty() ? cell.controls : cell.lead;
            while (regionIndex < regions.size() && regions.at(regionIndex).end <= cursor) ++regionIndex;
            if (regionIndex < regions.size() && regions.at(regionIndex).start == cursor) {
                const auto& region = regions.at(regionIndex);
                if (region.kind == alpha::RegionKind::Invalid || region.end > limit) return false;
                current += QStringView(text).mid(cursor, region.end - cursor);
                cursor = region.end;
            } else if (c == u',') {
                ++cursor;
                cell.comma = true;
                second += 240. / bpm / division;
                break;
            } else if (c.isSpace()) {
                current += c;
                ++cursor;
            } else if (QStringView(text).mid(cursor, 2) == u"||") {
                const int lf = text.indexOf(u'\n', cursor);
                const int end = lf < 0 || lf >= limit ? limit : lf + 1;
                // A comment after a note cannot swallow the other half of an Each.
                auto& comment = cell.notes.isEmpty() ? current : cell.lead;
                comment += QStringView(text).mid(cursor, end - cursor);
                if (!comment.endsWith(u'\n')) comment += u'\n';
                cursor = end;
            } else if (alpha::startsCommand(text, cursor)) {
                const int close = alpha::commandEnd(text, cursor);
                if (close < 0 || close >= limit || !cell.notes.isEmpty()) return false;
                cell.controls += QStringView(text).mid(cursor, close - cursor + 1);
                cursor = close + 1;
            } else if (c == u'{' || c == u'(') {
                if (!cell.notes.isEmpty()) return false;
                const int close = text.indexOf(c == u'{' ? u'}' : u')', cursor + 1);
                if (close < 0 || close >= limit) return false;
                const auto value = QStringView(text).mid(cursor + 1, close - cursor - 1).trimmed();
                bool ok = false;
                if (c == u'{') {
                    division = value.toInt(&ok);
                    if (!ok || division <= 0) return false;
                } else {
                    bpm = value.toDouble(&ok);
                    if (!ok || !std::isfinite(bpm) || bpm <= 0) return false;
                    cell.controls += QStringView(text).mid(cursor, close - cursor + 1);
                    cell.setsBpm = true;
                }
                cursor = close + 1;
            } else if (c == u'~' || c == u'[') {
                const int close = c == u'~' ? alpha::decorationEnd(text, cursor)
                                            : text.indexOf(u']', cursor + 1);
                if (close < 0 || close >= limit) return false;
                cell.notes += QStringView(text).mid(cursor, close - cursor + 1);
                cursor = close + 1;
            } else {
                cell.notes += c;
                ++cursor;
            }
        }
        cell.notes = cell.notes.trimmed();
        cell.bpm = bpm;
        cell.division = division;
        return std::isfinite(second);
    }
};

bool includeDivision(int& grid, int division)
{
    const int factor = division / std::gcd(grid, division);
    if (factor > kMaxSubdivision / grid) return false;
    grid *= factor;
    return true;
}

// Two clocks can cross a tempo change at different local subdivisions.
// Express each stream event as a fractional whole note inside its main cell.
struct Projection {
    int mainCell;
    double fraction;
};

bool project(const QVector<Cell>& overlay, const QVector<Cell>& main, int& grid,
             QVector<Projection>& positions)
{
    int index = 0;
    for (const auto& event : overlay) {
        while (index + 1 < main.size() && main.at(index + 1).second <= event.second + kTimeEpsilon)
            ++index;
        const auto& cell = main.at(index);
        const double within = (event.second - cell.second) * cell.bpm / 240.;
        int factor = 1;
        for (; factor <= kMaxSubdivision / grid; ++factor) {
            const double ticks = within * grid * factor;
            if (std::abs(ticks - std::round(ticks)) < 1e-6) break;
        }
        if (factor > kMaxSubdivision / grid) return false;
        grid *= factor;
        positions.append({index, within});
    }
    return true;
}

QStringList staggeredGroups(const QString& notes)
{
    const auto visible = alpha::scanSource(notes).mainText;
    QStringList groups;
    int first = 0;
    for (int i = 0; i < notes.size(); ++i) {
        if (visible.at(i) == u'~') {
            i = std::max(i, alpha::decorationEnd(notes, i));
        } else if (visible.at(i) == u'`') {
            groups.append(notes.mid(first, i - first));
            first = i + 1;
        }
    }
    groups.append(notes.mid(first));
    return groups;
}

QString each(const QString& overlay, const QString& main)
{
    if (overlay.isEmpty()) return main;
    if (main.isEmpty()) return overlay;
    if (!overlay.contains(u'`')) return overlay + u'/' + main;
    // Stagger offsets apply to every subsequent note in the same slot.
    // Pair groups at the same offset before joining the groups again.
    auto result = staggeredGroups(overlay);
    const auto other = staggeredGroups(main);
    for (int i = 0; i < other.size(); ++i) {
        if (i >= result.size()) result.append(other.at(i));
        else if (result.at(i).isEmpty()) result[i] = other.at(i);
        else if (!other.at(i).isEmpty()) result[i] += u'/' + other.at(i);
    }
    return result.join(u'`');
}

bool sameTime(double a, double b)
{
    return std::abs(a - b) < kTimeEpsilon;
}

bool sameCommand(const alpha::Event& a, const alpha::Event& b)
{
    const auto parameters = [](const alpha::Event& event) {
        const auto& curve = event.curve;
        const auto& text = event.subtitle;
        return std::tie(event.kind, event.target, event.name, event.arguments, event.bpm, event.reset,
                        curve.from.x, curve.from.y, curve.from.z, curve.to.x, curve.to.y, curve.to.z,
                        curve.easing, curve.power, text.text, text.font, text.index, text.x, text.y,
                        text.size, text.typewriter, text.centered, text.rgb);
    };
    return parameters(a) == parameters(b) && sameTime(a.second, b.second)
        && sameTime(a.curve.duration, b.curve.duration)
        && sameTime(a.subtitle.duration, b.subtitle.duration)
        && sameTime(a.subtitle.transition, b.subtitle.transition);
}

bool sameTiming(SimaiParseResult& before, SimaiParseResult& after)
{
    if (!sameTime(before.exportStart, after.exportStart) || !sameTime(before.exportEnd, after.exportEnd)
        || !std::equal(before.measureLineSeconds.cbegin(), before.measureLineSeconds.cend(),
                       after.measureLineSeconds.cbegin(), after.measureLineSeconds.cend(), sameTime)
        || !std::equal(before.alphaEvents.cbegin(), before.alphaEvents.cend(),
                       after.alphaEvents.cbegin(), after.alphaEvents.cend(), sameCommand)) return false;

    // Each grouping and stream IDs intentionally change. Preserve all
    // authored instants, including a slide's wait and its segment lengths.
    const auto key = [](const TimelineNoteMarker& n) {
        return std::tie(n.type, n.lane, n.dZone, n.touchPad, n.endLane, n.slideDisplayKey);
    };
    const auto order = [&](const auto& a, const auto& b) {
        if (key(a) != key(b)) return key(a) < key(b);
        return std::tie(a.second, a.endSecond, a.slideTraceSecond)
            < std::tie(b.second, b.endSecond, b.slideTraceSecond);
    };
    std::sort(before.noteMarkers.begin(), before.noteMarkers.end(), order);
    std::sort(after.noteMarkers.begin(), after.noteMarkers.end(), order);
    return std::equal(before.noteMarkers.cbegin(), before.noteMarkers.cend(),
                      after.noteMarkers.cbegin(), after.noteMarkers.cend(), [&](const auto& a, const auto& b) {
        return key(a) == key(b) && sameTime(a.second, b.second) && sameTime(a.endSecond, b.endSecond)
            && sameTime(a.slideTraceSecond, b.slideTraceSecond)
            && sameTime(a.carrierHoldSeconds, b.carrierHoldSeconds)
            && std::equal(a.slideSegmentDurations.cbegin(), a.slideSegmentDurations.cend(),
                          b.slideSegmentDurations.cbegin(), b.slideSegmentDurations.cend(), sameTime);
    });
}

}  // namespace

bool selectionInNoteStream(const QString& text, int anchor, int position)
{
    if (!text.contains(u"@{") && !text.contains(u"@*")) return false;
    const auto source = alpha::scanSource(text);
    return selectedStream(source, anchor, position) != nullptr;
}

StreamMergeResult mergeNoteStream(const QString& text, int anchor, int position)
{
    const auto source = alpha::scanSource(text);
    const auto* region = selectedStream(source, anchor, position);
    if (!region) return {Failure::OutsideStream};

    Reader main{text, source.regions};
    while (main.cursor < region->start) {
        Cell cell;
        if (!main.read(region->start, cell) || (!cell.comma && !cell.notes.isEmpty()))
            return {Failure::InvalidSource};
    }
    QString prefix = QStringLiteral("(%1){%2}\n").arg(main.bpm, 0, 'g', 17).arg(main.division);
    main.second = 0;
    main.cursor = region->end;
    // Remove just the selected line's own line break (LF or CRLF).
    const int lineStart = region->start ? int(text.lastIndexOf(u'\n', region->start - 1)) + 1 : 0;
    if (QStringView(text).mid(lineStart, region->start - lineStart).trimmed().isEmpty()) {
        if (QStringView(text).mid(main.cursor, 2) == u"\r\n") main.cursor += 2;
        else if (main.cursor < text.size() && text.at(main.cursor) == u'\n') ++main.cursor;
    }

    const auto body = text.mid(region->contentStart, region->contentEnd - region->contentStart);
    const auto local = alpha::scanSource(body);
    for (const auto& span : local.regions)
        if (span.kind != alpha::RegionKind::Comment) return {Failure::InvalidSource};

    int grid = 1;
    Reader stream{body, local.regions};
    stream.bpm = main.bpm;
    QVector<Cell> overlay;
    int count = 0;
    bool lastNeedsSlot = false;
    while (stream.cursor < body.size()) {
        Cell cell;
        if (!stream.read(body.size(), cell)) return {Failure::InvalidSource};
        if (cell.comma && !includeDivision(grid, cell.division)) return {Failure::GridLimit};
        if (++count > kMaxSlots) return {Failure::TooManySlots};
        lastNeedsSlot = !cell.comma && cell.hasEvent();
        if (cell.hasEvent() || !cell.lead.trimmed().isEmpty()) overlay.append(std::move(cell));
    }
    if (stream.second <= 0 && !lastNeedsSlot) return {Failure::InvalidSource};

    // Include the full main slot if the stream ends partway through it.
    QVector<Cell> target;
    while (main.second < stream.second - kTimeEpsilon
           || (lastNeedsSlot && main.second <= stream.second + kTimeEpsilon)) {
        Cell cell;
        if (!main.read(text.size(), cell)) return {Failure::InvalidSource};
        if (!cell.comma) return {Failure::ShortMainStream};
        if (!includeDivision(grid, cell.division)) return {Failure::GridLimit};
        if (target.size() >= kMaxSlots) return {Failure::TooManySlots};
        target.append(std::move(cell));
    }
    if (target.isEmpty()) return {Failure::TimingConflict};
    QVector<Projection> positions;
    if (!project(overlay, target, grid, positions)) return {Failure::TimingConflict};
    int total = 0;
    for (const auto& cell : target) {
        total += grid / cell.division;
        if (total > kMaxSlots) return {Failure::TooManySlots};
    }

    QString output;
    output.reserve(main.cursor - region->start + total);
    const QString subdivision = QStringLiteral("{%1}").arg(grid);
    const Cell empty;
    int event = 0;
    for (int i = 0; i < target.size(); ++i) {
        const int steps = grid / target.at(i).division;
        for (int j = 0; j < steps; ++j) {
            const auto& base = j == 0 ? target.at(i) : empty;
            const bool aligned = event < positions.size() && positions.at(event).mainCell == i
                && qRound(positions.at(event).fraction * grid) == j;
            const auto& top = aligned ? overlay.at(event++) : empty;
            output += base.lead;
            output += top.lead;
            const bool bpmChange = top.setsBpm || base.setsBpm;
            if (i == 0 && j == 0 && !bpmChange) output += subdivision;
            output += top.controls;
            output += base.controls;
            if (bpmChange) output += subdivision;
            output += each(top.notes, base.notes);
            output += u',';
        }
    }
    if (event < overlay.size()) {
        // A trailing comment can sit exactly on the right boundary.
        if (event + 1 != overlay.size() || overlay.at(event).hasEvent()
            || !sameTime(overlay.at(event).second, main.second)) return {Failure::TimingConflict};
        output += overlay.at(event).lead;
    }
    const auto tail = QStringView(source.mainText).mid(main.cursor).trimmed();
    if (main.division != grid && !tail.isEmpty() && !tail.startsWith(u'{')
        && tail.compare(u"E", Qt::CaseInsensitive) != 0)
        output += QStringLiteral("{%1}").arg(main.division);

    // In legacy charts a grave accent is only a separator. Removing the
    // final Alpha feature must not retime staggered notes elsewhere.
    if (text.contains(u'`')) {
        QString candidate = text;
        candidate.replace(region->start, main.cursor - region->start, output);
        if (alpha::usesStaggeredNotes(candidate)) {
            // Carry the full chart's mode into the isolated timing check.
            prefix += QStringLiteral("@{4},\n");
        } else {
            const auto visible = alpha::maskCommands(alpha::scanSource(candidate).mainText);
            for (const auto& line : visible.split(u'\n')) {
                const int separator = line.indexOf(u'`');
                const int comment = line.indexOf(u"||");
                if (separator >= 0 && (comment < 0 || separator < comment))
                    return {Failure::TimingConflict};
            }
        }
    }
    // Validate only the affected segment. The final probe tests the elapsed
    // time and inherited tempo without depending on syntax elsewhere.
    const auto parse = [&](const QString& body) {
        return SimaiParser::validateSyntax(prefix + body + QStringLiteral("\n{4}1h[4:1],E"));
    };
    auto before = parse(text.mid(region->start, main.cursor - region->start));
    if (!before.ok) return {Failure::InvalidSource};
    auto after = parse(output);
    if (!after.ok || !sameTiming(before, after)) return {Failure::TimingConflict};
    return {Failure::None, region->start, main.cursor, output};
}

}  // namespace miacode::chart_transform
