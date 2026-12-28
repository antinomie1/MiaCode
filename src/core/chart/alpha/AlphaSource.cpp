#include "core/chart/alpha/AlphaSource.h"

#include "core/chart/alpha/AlphaSyntax.h"

#include <QRegularExpression>
#include <cmath>
#include <algorithm>

namespace miacode::alpha {

bool hasRegions(const QString& text)
{
    return text.contains(u'@') || text.contains(u"|*");
}

int backgroundColor(QStringView line)
{
    const auto value = line.trimmed();
    if (value.compare(u"@NULL", Qt::CaseInsensitive) == 0) return -1;
    if (value.size() != 7 || value.front() != u'@') return -2;
    if (!std::all_of(value.begin() + 1, value.end(), [](QChar c) {
            return (c >= u'0' && c <= u'9') || (c.toLower() >= u'a' && c.toLower() <= u'f');
        })) return -2;
    return value.mid(1).toInt(nullptr, 16);
}

bool skipDenseMeasures(double& start, double target, double duration, double epsilon)
{
    if (!std::isfinite(target) || !std::isfinite(start) || !(duration > 0)) return true;
    const auto elapsed = target - start;
    if (elapsed <= 0) return true;
    if (duration > epsilon && elapsed < 4096 * duration) return false;
    start = target - std::fmod(elapsed, duration);
    return true;
}

bool readMeter(QStringView line, int* numerator, int* denominator)
{
    static const QRegularExpression meter(QStringLiteral(R"(^@\s*([0-9]+)\s*/\s*([0-9]+))"));
    const auto match = meter.matchView(line);
    if (!match.hasMatch()) return false;
    *numerator = match.capturedView(1).toInt();
    *denominator = match.capturedView(2).toInt();
    return *numerator > 0 && *denominator > 0;
}

Source scanSource(const QString& text)
{
    Source source{text, {}};
    if (!hasRegions(text)) return source;
    const auto blank = [&](Region span) {
        source.regions.append(span);
        for (int i = span.start; i < span.end; ++i) {
            if (text.at(i) != u'\n' && text.at(i) != u'\r') source.mainText[i] = u' ';
        }
    };
    const auto view = QStringView(text);
    const int length = text.size();
    int lineStart = 0;
    for (int i = 0; i < length;) {
        if (text.at(i) == u'\n') {
            lineStart = ++i;
            continue;
        }
        const auto prefix = view.mid(i, 2);
        if (prefix == u"||") {
            const int end = text.indexOf(u'\n', i);
            if (end < 0) break;
            i = end;
            continue;
        }
        if (prefix == u"~[") {
            const int end = decorationEnd(view, i);
            if (end >= 0) {
                i = end + 1;
                continue;
            }
        }
        if (startsCommand(text, i)) {
            const int end = commandEnd(text, i);
            if (end >= 0) {
                i = end + 1;
                continue;
            }
        }
        if (prefix == u"|*") {
            const int end = text.indexOf(u"*|", i + 2);
            blank({RegionKind::Comment, i, end < 0 ? length : end + 2});
        } else if (prefix == u"@*" || prefix == u"@{") {
            const bool block = prefix == u"@*";
            int end = i + (block ? 2 : 1);
            const int start = end;
            for (; end < length; ++end) {
                if (view.mid(end, 2) == u"~[") {
                    const int close = decorationEnd(view, end);
                    if (close >= 0) end = close;
                } else if (startsCommand(text, end)) {
                    const int close = commandEnd(text, end);
                    if (close >= 0) end = close;
                } else if (!block && text.at(end) == u'\n') {
                    break;
                } else if (block && view.mid(end, 2) == u"*@") {
                    break;
                } else if (block && (view.mid(end, 2) == u"||" || view.mid(end, 2) == u"|*")) {
                    const bool multi = text.at(end + 1) == u'*';
                    const int close = text.indexOf(multi ? u"*|" : u"\n", end + 2);
                    end = close < 0 ? length - 1 : close + int(multi);
                }
            }
            const bool missing = block && end == length;
            blank({missing ? RegionKind::Invalid : RegionKind::Stream, i, end + (block && !missing ? 2 : 0),
                   0, 0, start, end});
        } else if (text.at(i) == u'@' && (view.mid(lineStart, i - lineStart).trimmed().isEmpty()
                   || (i > 0 && QStringView(u",})>").contains(text.at(i - 1))))) {
            int end = text.indexOf(u'\n', i);
            if (end < 0) end = length;
            const auto line = view.mid(i, end - i);
            const auto directive = line.trimmed();
            int num = 0, den = 0;
            RegionKind kind = RegionKind::Invalid;
            if (readMeter(line, &num, &den)) {
                kind = RegionKind::Meter;
                end = text.indexOf(u'/', i) + 1;
                while (end < length && text.at(end).isSpace() && text.at(end) != u'\n') ++end;
                while (end < length && text.at(end).isDigit()) ++end;
                if (end < length && text.at(end) == u'/') kind = RegionKind::Invalid;
            } else if (view.mid(lineStart, i - lineStart).trimmed().isEmpty()) {
                if (backgroundColor(directive) != -2) kind = RegionKind::Background;
                if (directive.compare(u"@start", Qt::CaseInsensitive) == 0) kind = RegionKind::Start;
                if (directive.compare(u"@end", Qt::CaseInsensitive) == 0) kind = RegionKind::End;
            }
            if (kind == RegionKind::Invalid) {
                // A malformed tag does not own the rest of the line.
                const int comma = line.indexOf(u',');
                if (comma >= 0) end = i + comma;
            }
            blank({kind, i, end, num, den});
        } else {
            ++i;
            continue;
        }
        const int end = source.regions.last().end;
        const int newline = text.lastIndexOf(u'\n', end - 1);
        if (newline >= i) lineStart = newline + 1;
        i = end;
    }
    return source;
}

bool usesStaggeredNotes(const QString& text)
{
    if (!text.contains(u"`")) return false;
    const auto source = scanSource(text);
    for (const auto& region : source.regions)
        if (region.kind == RegionKind::Stream) return true;
    const QStringView line(source.mainText);
    for (int i = 0; i < line.size(); ++i) {
        if (line.mid(i, 2) == u"||") {
            i = line.indexOf(u'\n', i);
            if (i < 0) break;
        } else if (line.mid(i, 2) == u"~[" || (line.at(i) == u'X' && i + 1 < line.size()
                   && QStringView(u"ABCDE").contains(line.at(i + 1)))) {
            return true;
        } else if (startsCommand(line, i)) {
            const int end = commandEnd(line, i);
            if (end < 0) continue;
            // Scalar HS existed before Alpha and keeps MiaCode's original grouping.
            const auto command = line.mid(i + 1, end - i - 1);
            if (!command.startsWith(u"HS*", Qt::CaseInsensitive) || command.contains(u'=')
                || command.contains(u'(')) return true;
            i = end;
        }
    }
    return false;
}

QString rewriteNoteRegions(const QString& text, const std::function<QString(const QString&)>& rewrite)
{
    const auto source = scanSource(text);
    if (source.regions.isEmpty()) return rewrite(text);
    int start = 0;
    QString output;
    for (const auto& region : source.regions) {
        output += rewrite(text.mid(start, region.start - start));
        if (region.kind == RegionKind::Stream) {
            output += text.mid(region.start, region.contentStart - region.start);
            output += rewriteNoteRegions(text.mid(region.contentStart, region.contentEnd - region.contentStart), rewrite);
            output += text.mid(region.contentEnd, region.end - region.contentEnd);
        } else {
            output += text.mid(region.start, region.end - region.start);
        }
        start = region.end;
    }
    return output + rewrite(text.mid(start));
}

}  // namespace miacode::alpha
