// Based on MajdataViewAlpha's NoteExpression and TrajectoryCarrierDrop
// (GPL-3.0). The suffix changes a visual, never the underlying input pad.
#include "core/chart/alpha/AlphaInheritance.h"

#include "common/TaskCancellation.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace miacode::alpha {

namespace {

struct Message {
    const char* en;
    const char* zh;
    const char* ja;
};

constexpr Message invalid{"Expected ~[image], ~[distance] or ~[slide]", "应写成 ~[图片]、~[距离] 或 ~[滑条]", "~[画像]、~[距離] または ~[スライド] を指定してください"};
constexpr Message image{"Expected a relative PNG/JPG/JPEG path without '..'", "图片需要相对路径，仅支持 PNG/JPG/JPEG，不能含 '..'", "画像は '..' を含まない PNG/JPG/JPEG の相対パスです"};
constexpr Message cluster{"Decorate one note at a time, separating notes with /", "请用 / 分开音符，再分别指定 ~[]", "ノーツを / で区切り、それぞれに ~[] を指定してください"};
constexpr Message duplicate{"Duplicate image for the same note", "同一音符不能重复指定图片", "同じノーツに画像を複数指定できません"};
constexpr Message distance{"Touch distance must be between 0 and 10", "Touch 距离应为 0 到 10", "タッチ距離は 0～10 です"};
constexpr Message directed{"Distance is only valid on A/B/D/E touches", "距离仅支持 A、B、D、E 区普通 Touch", "距離は A、B、D、E の通常タッチにのみ指定できます"};
constexpr Message pathOnly{"Use one complete slide inside ~[...]", "~[] 里应写一条含时长的完整滑条", "~[] の中には長さを含むスライドを一つ指定してください"};
constexpr Message route{"A note can borrow only one path and cannot itself be a slide", "每个音符只能借一条轨迹，借用后不能再接滑条", "借りられる経路は一つだけで、スライドには付けられません"};
constexpr Message wifi{"Wi-Fi has three paths and cannot be borrowed", "Wi-Fi 有三条轨迹，不能借用", "Wi-Fi は経路が三つあるため借りられません"};

struct Suffix {
    int offset;
    int baseOffset;
    QStringView body;
    bool trajectory() const { return body.contains(u'['); }
};

bool extract(QStringView token, Inheritance& result, QVector<Suffix>& suffixes)
{
    int start = 0;
    for (int i = 0; i < token.size(); ++i) {
        if (token.at(i) != u'~') continue;
        result.baseToken += token.mid(start, i - start);
        int depth = 1;
        int end = i + 2;
        if (token.mid(i, 2) == u"~[") {
            while (end < token.size()) {
                if (token.at(end) == u'[') ++depth;
                if (token.at(end) == u']' && --depth == 0) break;
                ++end;
            }
        }
        if (depth || end == i + 2 || result.baseToken.isEmpty()) {
            result.error = QString::fromUtf8(invalid.en);
            result.offset = i;
            return false;
        }
        suffixes.append({i, int(result.baseToken.size()), token.mid(i + 2, end - i - 2)});
        i = end;
        start = end + 1;
    }
    result.baseToken += token.mid(start);
    return true;
}

bool imagePath(QStringView value, QString& target)
{
    QString file = value.toString().trimmed().replace(u'\\', u'/');
    if (file.contains(u':') || file.startsWith(u'/') || file.contains(u"//")
        || file.contains(u'\n') || file.contains(u'\r') || file.contains(u'\0')) return false;
    if (!file.endsWith(u".png", Qt::CaseInsensitive) && !file.endsWith(u".jpg", Qt::CaseInsensitive)
        && !file.endsWith(u".jpeg", Qt::CaseInsensitive)) return false;
    if (file.lastIndexOf(u'.') <= file.lastIndexOf(u'/') + 1) return false;
    for (const auto part : QStringView(file).tokenize(u'/'))
        if (part == u".." || part == u".") return false;
    target = file;
    return true;
}

bool slideShape(QStringView note)
{
    for (QChar c : note) {
        if (c == u'[') break;
        if (QStringView(u"-<>^vVPQpqrszwWK").contains(c)) return true;
    }
    return false;
}

bool readTrajectory(const Suffix& suffix, Inheritance& result, double second, double bpm, SlideTimingParser parseTiming)
{
    const auto body = suffix.body;
    if (!result.trajectory.isEmpty() || result.touchRadius >= 0 || slideShape(result.baseToken)) {
        result.error = QString::fromUtf8(route.en);
        return false;
    }
    if (body.contains(u'~') || body.contains(u'*') || !slideShape(body)) {
        result.error = QString::fromUtf8(pathOnly.en);
        return false;
    }
    if (body.contains(u'w', Qt::CaseInsensitive)) {
        result.error = QString::fromUtf8(wifi.en);
        result.offset += body.indexOf(u'w', 0, Qt::CaseInsensitive);
        result.length = 1;
        return false;
    }

    // Borrowing takes the path's movement duration, never its head wait.
    const auto parsed = parseExtendedSlide(body, second, bpm, parseTiming);
    if (!parsed.error.isEmpty()) {
        result.error = parsed.error;
        result.offset += parsed.offset;
        result.length = parsed.length;
        return false;
    }
    const auto& slide = parsed.slide;
    result.duration = std::max(0.01, slide.endSecond - slide.slideTraceSecond);
    if (slide.slideSegmentPoints.size() == 1) {
        result.trajectory = slide.slideSegmentPoints.front();
        return true;
    }
    // Individually timed key segments become one arc-length path in View.
    QVector<QPointF> points;
    QVector<double> distances;
    double length = 0;
    for (const auto& segment : slide.slideSegmentPoints) {
        for (auto p : segment) {
            if (!points.isEmpty()) {
                const QPointF delta = p - points.back();
                const double step = std::hypot(delta.x(), delta.y());
                if (step < 1e-7) continue;
                length += step;
            }
            points.append(p);
            distances.append(length);
        }
    }
    if (points.size() < 2) {
        result.error = QString::fromUtf8(pathOnly.en);
        return false;
    }
    int next = 1;
    result.trajectory.reserve(points.size());
    for (int i = 0; i < points.size(); ++i) {
        task::CancellationScope::checkpoint();
        const double at = length * i / (points.size() - 1);
        while (next + 1 < points.size() && distances[next] < at) ++next;
        const double t = (at - distances[next - 1]) / (distances[next] - distances[next - 1]);
        result.trajectory.append(points[next - 1] + (points[next] - points[next - 1]) * t);
    }
    return true;
}

QString transformCarrier(QStringView token, chart_transform::ChartTransformOp op)
{
    if (slideShape(token)) return transformExtendedSlide(token, op);
    if (token.isEmpty() || token.front() == u'C') return token.toString();
    const int digit = token.front().isDigit() ? 0 : 1;
    if (digit >= token.size() || token.at(digit) < u'1' || token.at(digit) > u'8') return token.toString();
    const bool shifted = token.front() == u'D' || token.front() == u'E' || token.mid(1, 1) == u"d";
    QString output = token.toString();
    const int lane = token.at(digit).digitValue();
    output[digit] = QChar(u'0' + mappedLane(lane, shifted, op));
    return output;
}

}  // namespace

int Inheritance::sourceOffset(int baseOffset) const
{
    int result = baseOffset;
    for (const auto& [position, length] : annotations) {
        if (position > baseOffset) break;
        result += length;
    }
    return result;
}

Inheritance parseInheritance(QStringView token, double second, double bpm, SlideTimingParser parseTiming)
{
    Inheritance result;
    QVector<Suffix> suffixes;
    if (!extract(token, result, suffixes)) return result;
    if (!suffixes.isEmpty() && result.baseToken.size() > 1
        && std::all_of(result.baseToken.cbegin(), result.baseToken.cend(),
            [](QChar ch) { return ch >= u'1' && ch <= u'8'; })) {
        result.error = QString::fromUtf8(cluster.en);
        result.offset = suffixes.front().offset;
        return result;
    }
    for (const auto& suffix : std::as_const(suffixes)) {
        result.annotations.append({suffix.baseOffset, int(suffix.body.size()) + 3});
        result.offset = suffix.offset + 2;
        result.length = int(suffix.body.size());
        if (suffix.trajectory()) {
            if (!readTrajectory(suffix, result, second, bpm, parseTiming)) break;
            continue;
        }
        bool numeric = false;
        const double radius = suffix.body.toDouble(&numeric);
        if (numeric) {
            const auto& base = result.baseToken;
            if (!std::isfinite(radius) || radius < 0 || radius > 10) {
                result.error = QString::fromUtf8(distance.en);
                break;
            }
            if (result.touchRadius >= 0 || !QStringView(u"ABDE").contains(base.front())
                || suffix.baseOffset != 2 || base.contains(u'h') || slideShape(base)
                || !result.trajectory.isEmpty()) {
                result.error = QString::fromUtf8(directed.en);
                break;
            }
            result.touchRadius = radius;
            continue;
        }
        // A same-head group shares a head, but each * branch has its own trail.
        const auto preceding = QStringView(result.baseToken).left(suffix.baseOffset);
        const int branch = slideShape(preceding) ? int(preceding.count(u'*')) : -1;
        if (branch >= result.trackImages.size()) result.trackImages.resize(branch + 1);
        auto& target = branch < 0 ? result.headImagePath : result.trackImages[branch];
        if (!target.isEmpty()) {
            result.error = QString::fromUtf8(duplicate.en);
            break;
        }
        if (!imagePath(suffix.body, target)) {
            const bool missingDuration = !suffix.body.contains(u'.') && slideShape(suffix.body)
                && QStringView(u"12345678ABCDE").contains(suffix.body.front());
            result.error = QString::fromUtf8(missingDuration ? pathOnly.en : image.en);
            break;
        }
    }
    return result;
}

void applyInheritance(TimelineNoteMarker& marker, const Inheritance& inheritance, int branch)
{
    marker.headImagePath = inheritance.headImagePath;
    if (marker.type == u"slide" || marker.type == u"wifi")
        marker.trackImagePath = inheritance.trackImages.value(branch);
    marker.touchRadius = inheritance.touchRadius;
    if (inheritance.trajectory.isEmpty()) return;
    marker.borrowedPath = true;
    marker.fakeHead = marker.fakeTrack = true;
    marker.carrierHoldSeconds = std::max(0.0, marker.endSecond - marker.second);
    marker.slideTraceSecond = marker.second;
    marker.endSecond = marker.second + inheritance.duration;
    marker.slideSegmentPoints = {inheritance.trajectory};
    marker.slideSegmentDurations = {inheritance.duration};
    marker.slideSegmentShootSeconds = {marker.second};
}

QPointF displayTouchPoint(const TimelineNoteMarker& marker)
{
    if (marker.touchRadius < 0) return marker.touchPoint;
    constexpr QPointF center(270, 270);
    const auto offset = marker.touchPoint - center;
    const double radius = std::hypot(offset.x(), offset.y());
    return radius > 0 ? center + offset * (50 * marker.touchRadius / radius) : marker.touchPoint;
}

QString localizeInheritanceError(const QString& message, bool japanese)
{
    for (const auto* item : {&invalid, &image, &cluster, &duplicate, &distance, &directed, &pathOnly, &route, &wifi})
        if (message == QLatin1StringView(item->en))
            return QString::fromUtf8(japanese ? item->ja : item->zh);
    return localizePathError(message, japanese);
}

QString transformInheritedNote(QStringView token, chart_transform::ChartTransformOp op)
{
    Inheritance parsed;
    QVector<Suffix> suffixes;
    if (!extract(token, parsed, suffixes)) return token.toString();
    QString output = transformCarrier(parsed.baseToken, op);
    // Reinsert from right to left. A mirrored D path may require SlideCode
    // for its final chord, so anchor its skin relative to the token's end.
    const int sizeDelta = int(output.size() - parsed.baseToken.size());
    for (auto it = suffixes.crbegin(); it != suffixes.crend(); ++it) {
        const bool track = slideShape(QStringView(parsed.baseToken).left(it->baseOffset));
        const int at = it->baseOffset + (track ? sizeDelta : 0);
        const QString body = it->trajectory() ? transformExtendedSlide(it->body, op) : it->body.toString();
        output.insert(at, QStringLiteral("~[") + body + u']');
    }
    return output;
}

}  // namespace miacode::alpha
