// Extended path grammar adapted from MajdataViewAlpha's SlidePathParser,
// SlideSyntaxValidator and SlideCodeParser (GPL-3.0).
#include "core/chart/alpha/AlphaPathInternal.h"

#include "common/TaskCancellation.h"
#include "core/chart/parser/NoteDuration.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace miacode::alpha {
namespace path {

struct Diagnostic {
    Error reason;
    const char* english;
    const char* chinese;
    const char* japanese;
};

constexpr Diagnostic diagnostics[] = {
    {Error::Start, "Invalid slide start", "滑条起点无效", "スライドの始点が無効です"},
    {Error::End, "Expected a slide endpoint", "缺少有效的滑条终点", "スライドの終点を指定してください"},
    {Error::Turn, "Expected a V turn", "V 滑条缺少拐点", "V スライドの折り返し位置を指定してください"},
    {Error::Orbit, "P/Q requires an orbit number from 0 to 9", "P/Q 需要 0 到 9 的绕行圆编号", "P/Q の円番号は 0～9 です"},
    {Error::Shape, "Invalid slide shape or missing K", "滑条形状无效或缺少 K", "スライドの形状が無効か、K がありません"},
    {Error::MissingNumber, "Missing SlideCode parameter", "SlideCode 指令缺少参数", "SlideCode の引数がありません"},
    {Error::CodeNode, "SlideCode A/B nodes must be 1 to 8", "SlideCode 的 A/B 节点必须是 1 到 8", "SlideCode の A/B ノードは 1～8 です"},
    {Error::OrbitDirection, "Insert A, B or C between P and Q", "P 与 Q 之间需要 A、B 或 C 节点", "P と Q の間に A、B または C を挿入してください"},
    {Error::Concentric, "Orbits 0 and 9 cannot connect directly", "0 号圈与 9 号圈不能直接连接", "円 0 と円 9 は直接接続できません"},
    {Error::Tangent, "A node inside an orbit has no tangent", "节点在圆内，无法作切线", "円の内部のノードには接線を引けません"},
    {Error::Judgment, "SlideCode path skips a required sensor region", "SlideCode 路径跳过了必需的判定区", "SlideCode の経路が必要な判定領域を飛ばしています"},
    {Error::HeadModifier, "Invalid or duplicate slide head modifier", "滑条头修饰符无效或重复", "スライド始点の修飾子が無効か重複しています"},
    {Error::BodyModifier, "Only b/m on a timed or final slide segment are allowed here", "滑条体仅可在末段或有独立时长的段上标 b、m", "b、m は終端か長さを指定した区間の末尾にのみ付けられます"},
    {Error::MissingDuration, "Slide requires a final duration such as [8:1]", "滑条末尾缺少时长，如 [8:1]", "スライドの末尾に長さ（例 [8:1]）が必要です"},
    {Error::BadDuration, "Invalid slide duration or delay", "滑条时长或延迟无效", "スライドの長さか待ち時間が無効です"},
    {Error::MixedDuration, "Use one final duration or a duration for each segment", "请在最后写一个总时长，或给每段各写一个时长", "末尾に全体の長さを指定するか、全区間に長さを指定してください"},
    {Error::TouchDuration, "Use a single total duration for a connected touch slide", "连接 Touch Slide 只能在末尾写一个总时长", "連結タッチスライドの長さは末尾に一度だけ指定してください"},
    {Error::TouchShape, "Touch slides cannot use s, z or w", "Touch Slide 不支持 s、z 或 w", "タッチスライドに s、z、w は使えません"},
    {Error::RepeatedArc, "Repeated < or > requires a touch position", "连写 < 或 > 需要 Touch 区位置", "<、> の連続指定にはタッチ位置が必要です"},
    {Error::Empty, "This slide path has zero length", "该滑条路径长度为零", "スライド経路の長さが 0 です"},
    {Error::Straight, "A straight slide must skip at least one key", "直线滑条起终点至少要隔开一键", "直線スライドはボタンを一つ以上空けてください"},
    {Error::ShortArc, "A ^ slide cannot end at the same or opposite key", "^ 滑条不能落在同键或对键", "^ は同じボタンや正反対のボタンで終了できません"},
    {Error::Opposite, "This slide must end at the opposite key", "该滑条必须落在对键", "この形状の終点は正反対のボタンです"},
    {Error::LargeV, "V turns two keys from the start and must not return to it", "V 拐点应距起点两键，终点离拐点至少两键且不能回到起点", "V は 2 ボタン先で折り返し、そこから 2 ボタン以上離れた始点以外で終了します"},
    {Error::ViaCenter, "A v slide cannot end at the opposite key", "v 滑条不能落在对键", "v の終点に正反対のボタンは使えません"},
    {Error::Wifi, "Wi-Fi cannot be part of a slide chain", "Wi-Fi 不能作为连接滑条的一段", "連結スライドには Wi-Fi を使えません"}
};

QString errorMessage(Error reason)
{
    for (const auto& message : diagnostics)
        if (message.reason == reason) return QString::fromUtf8(message.english);
    return {};
}

void fail(PathResult& result, Error reason, int offset, int length)
{
    result.error = errorMessage(reason);
    result.offset = offset;
    result.length = qMax(1, length);
}

namespace {

bool laneDigit(QChar c)
{
    return c >= u'1' && c <= u'8';
}

int interval(int a, int b)
{
    const int delta = std::abs(a - b);
    return std::min(delta, 8 - delta);
}

bool upper(int lane)
{
    return lane <= 2 || lane >= 7;
}

class Reader
{
public:
    explicit Reader(QStringView text) : text_(text) {}

    Position head;
    QStringView modifiers;
    QVector<Segment> segments;
    bool trackBreak = false;
    bool trackMine = false;

    bool read(PathResult& result)
    {
        if (!position(head)) return reject(result, Error::Start, at_);
        const int headEnd = at_;
        while (isModifier(peek())) {
            const QChar c = peek();
            const auto previous = text_.mid(headEnd, at_ - headEnd);
            if (c == u'$' || previous.contains(c)
                || ((c == u'!' || c == u'?') && (previous.contains(u'!') || previous.contains(u'?'))))
                return reject(result, Error::HeadModifier, at_);
            ++at_;
        }
        modifiers = text_.mid(headEnd, at_ - headEnd);
        Position current = head;
        while (at_ < text_.size()) {
            task::CancellationScope::checkpoint();
            Segment segment;
            segment.start = current;
            segment.shapeOffset = at_;
            if (!readShape(segment, result)) return false;
            if (!position(segment.end)) return reject(result, Error::End, at_);
            current = segment.end;
            if (!readBody(segment, result)) return false;

            if (peek() == u'[') {
                const int end = text_.indexOf(u']', at_ + 1);
                if (end < 0) return reject(result, Error::BadDuration, at_);
                segment.durationOffset = at_;
                segment.duration = text_.mid(at_ + 1, end - at_ - 1);
                at_ = end + 1;
                if (!readBody(segment, result)) return false;
            } else if (segment.bodyOffset >= 0 && at_ < text_.size()) {
                return reject(result, Error::BodyModifier, segment.bodyOffset);
            }
            if (!validate(segment, result)) return false;
            segments.append(std::move(segment));
        }
        if (segments.isEmpty()) return reject(result, Error::Shape, at_);
        return true;
    }

private:
    QStringView text_;
    int at_ = 0;

    QChar peek() const { return at_ < text_.size() ? text_.at(at_) : QChar(); }

    static bool isModifier(QChar c) { return QStringView(u"bxfm!?$").contains(c); }

    bool reject(PathResult& result, Error reason, int offset) const
    {
        fail(result, reason, qMin(offset, qMax(0, int(text_.size()) - 1)));
        return false;
    }

    bool position(Position& pos)
    {
        const QChar first = peek();
        if (first == u'C') {
            pos.area = 'C';
            pos.lane = 8;
            ++at_;
            if (peek() == u'1' || peek() == u'2') ++at_;
        } else {
            if (QStringView(u"ABDE").contains(first)) {
                pos.area = first.toLatin1();
                ++at_;
            }
            if (!laneDigit(peek())) return false;
            pos.digitOffset = at_;
            pos.lane = peek().digitValue();
            ++at_;
            if (!pos.touch() && peek() == u'd') {
                pos.dZone = true;
                ++at_;
            }
        }
        // Image overrides do not participate in geometry or lane transforms.
        if (text_.mid(at_, 2) == u"~[") {
            const int end = text_.indexOf(u']', at_ + 2);
            if (end < 0) return false;
            at_ = end + 1;
        }
        return true;
    }

    bool readBody(Segment& segment, PathResult& result)
    {
        while (isModifier(peek())) {
            if (segment.bodyOffset < 0) segment.bodyOffset = at_;
            if (peek() == u'b' && !trackBreak) trackBreak = true;
            else if (peek() == u'm' && !trackMine) trackMine = true;
            else return reject(result, Error::BodyModifier, at_);
            ++at_;
        }
        return true;
    }

    bool code(Segment& segment, int terminator, PathResult& result)
    {
        // A/B/P/Q repeat their command while adjacent digits continue.
        while (at_ < terminator) {
            const int commandOffset = at_;
            const char command = peek().toLatin1();
            if (command == 'C') {
                segment.code.append(Instruction{'C', 0, at_++});
                continue;
            }
            if (command != 'A' && command != 'B' && command != 'P' && command != 'Q')
                return reject(result, Error::Shape, at_);
            ++at_;
            if (at_ == terminator || !peek().isDigit())
                return reject(result, Error::MissingNumber, commandOffset);
            while (at_ < terminator && peek().isDigit()) {
                const Instruction current{command, peek().digitValue(), at_};
                if (!current.orbit() && !laneDigit(peek()))
                    return reject(result, Error::CodeNode, at_);
                if (!segment.code.isEmpty() && current.orbit() && segment.code.last().orbit()) {
                    const auto& last = segment.code.last();
                    if (last.command != command)
                        return reject(result, Error::OrbitDirection, commandOffset);
                    if ((last.argument == 9 && current.argument == 0) || (last.argument == 0 && current.argument == 9))
                        return reject(result, Error::Concentric, at_);
                }
                segment.code.append(current);
                ++at_;
            }
        }
        ++at_;  // K
        segment.shape = text_.mid(segment.shapeOffset, at_ - segment.shapeOffset);
        return true;
    }

    bool readShape(Segment& segment, PathResult& result)
    {
        int end = at_;
        while (end < text_.size() && (QStringView(u"ABCPQ").contains(text_.at(end))
                                      || (text_.at(end) >= u'0' && text_.at(end) <= u'9'))) ++end;
        if (end < text_.size() && text_.at(end) == u'K') return code(segment, end, result);

        const auto c = peek();
        if (!QStringView(u"-<>^vVPQpqrszw").contains(c)) return reject(result, Error::Shape, at_);
        ++at_;
        if (c == u'<' || c == u'>') {
            while (peek() == c) ++at_;
            if (peek() == u'<' || peek() == u'>') return reject(result, Error::Shape, at_);
        } else if ((c == u'p' || c == u'q') && peek() == c) {
            ++at_;
        } else if (c == u'r') {
            if (peek() != u'p' && peek() != u'q') return reject(result, Error::Shape, at_ - 1);
            ++at_;
        }
        segment.shape = text_.mid(segment.shapeOffset, at_ - segment.shapeOffset);
        if (c == u'V') {
            if (!position(segment.middle)) return reject(result, Error::Turn, at_);
        } else if (c == u'P' || c == u'Q') {
            if (peek() < u'0' || peek() > u'9') return reject(result, Error::Orbit, at_);
            segment.orbit = peek().digitValue();
            ++at_;
        }
        return true;
    }

    bool validate(const Segment& segment, PathResult& result) const
    {
        if (segment.isCode()) return true;
        const auto& start = segment.start;
        const auto& end = segment.end;
        const auto shape = segment.shape;
        const int offset = segment.shapeOffset;
        if (segment.usesTouchGeometry()) {
            if (shape == u"w" || shape == u"s" || shape == u"z")
                return reject(result, Error::TouchShape, offset);
            if (start.area == end.area && start.lane == end.lane && start.dZone == end.dZone) {
                if (shape == u"-" || shape == u"^"
                    || (start.area == 'C' && shape != u"V" && segment.orbit < 0))
                    return reject(result, Error::Empty, offset);
            }
            return true;
        }
        const int delta = interval(start.lane, end.lane);
        if (shape.size() > 1 && (shape.front() == u'<' || shape.front() == u'>'))
            return reject(result, Error::RepeatedArc, offset);
        if (shape == u"w" && (!segments.isEmpty() || at_ < text_.size()))
            return reject(result, Error::Wifi, offset);
        if ((shape == u"s" || shape == u"z" || shape == u"w") && delta != 4)
            return reject(result, Error::Opposite, offset);
        if (shape == u"-" && delta < 2) return reject(result, Error::Straight, offset);
        if (shape == u"v" && delta == 4) return reject(result, Error::ViaCenter, offset);
        if (shape == u"^" && (delta == 0 || delta == 4)) return reject(result, Error::ShortArc, offset);
        if (shape == u"V" && (interval(start.lane, segment.middle.lane) != 2 || !delta
                              || interval(segment.middle.lane, end.lane) < 2))
            return reject(result, Error::LargeV, offset);
        return true;
    }
};

bool timings(const Reader& reader, double bpm, SlideTimingParser parseTiming, bool touchGeometry,
             PathResult& result)
{
    const auto& segments = reader.segments;
    const auto& last = segments.back();
    auto& marker = result.slide;
    if (last.durationOffset < 0) {
        fail(result, Error::MissingDuration, last.shapeOffset);
        return false;
    }
    double end = marker.second;
    for (const Segment& segment : segments) {
        if (segment.durationOffset < 0) continue;
        if (touchGeometry && &segment != &last) {
            fail(result, Error::TouchDuration, segment.durationOffset, int(segment.duration.size()) + 2);
            return false;
        }
        double wait = 0;
        double duration = 0;
        bool valid = false;
        const QString signature = segment.duration.toString();
        if (signature.startsWith(u'#') && signature.count(u'#') == 1) {
            duration = segment.duration.mid(1).toDouble(&valid);
            wait = 60.0 / bpm;
        } else if (parseTiming && !signature.startsWith(u'-')) {
            valid = parseTiming(signature, bpm, &wait, &duration);
        }
        if (marker.slideSegmentDurations.isEmpty()) end += wait;
        end += duration;
        if (!valid || !simai::fitsJudgeClock(wait) || duration <= 0 || !simai::fitsJudgeClock(end)) {
            fail(result, Error::BadDuration, segment.durationOffset, int(segment.duration.size()) + 2);
            return false;
        }
        if (marker.slideSegmentDurations.isEmpty()) marker.slideTraceSecond = marker.second + wait;
        marker.slideSegmentDurations.append(duration);
    }
    if (marker.slideSegmentDurations.size() != 1 && marker.slideSegmentDurations.size() != segments.size()) {
        fail(result, Error::MixedDuration, last.durationOffset, int(last.duration.size()) + 2);
        return false;
    }
    marker.endSecond = marker.slideTraceSecond;
    for (double duration : std::as_const(marker.slideSegmentDurations)) {
        marker.slideSegmentShootSeconds.append(marker.endSecond);
        marker.endSecond += duration;
    }
    return true;
}

void setHead(const Reader& reader, PathResult& result)
{
    auto& slide = result.slide;
    const auto& start = reader.head;
    const auto modifiers = reader.modifiers;
    slide.lane = start.lane;
    slide.dZone = start.dZone;
    slide.endLane = reader.segments.back().end.lane;
    slide.trackBreak = reader.trackBreak;
    slide.trackMine = reader.trackMine;
    slide.headlessImmediate = modifiers.contains(u'!');
    const bool withHead = !slide.headlessImmediate && !modifiers.contains(u'?');
    slide.hasHeadStar = withHead && !start.touch();
    if (slide.hasHeadStar) {
        slide.headBreak = modifiers.contains(u'b');
        slide.headMine = modifiers.contains(u'm');
        slide.headEx = modifiers.contains(u'x');
        slide.isFirework = modifiers.contains(u'f');
    } else if (withHead) {
        TimelineNoteMarker& head = result.touchHead.emplace();
        head.second = slide.second;
        head.type = QStringLiteral("touch");
        head.lane = head.endLane = 9;
        head.touchPad = start.text();
        head.touchPoint = touchPadCenter(head.touchPad);
        head.alphaTouchLayout = true;
        head.isBreak = modifiers.contains(u'b');
        head.isMine = modifiers.contains(u'm');
        head.isFirework = modifiers.contains(u'f');
    }
    slide.isBreak = slide.headBreak || slide.trackBreak;
}

using Op = chart_transform::ChartTransformOp;

void reflect(QChar& shape)
{
    static constexpr QStringView original = u"pqPQsz";
    static constexpr QStringView reflected = u"qpQPzs";
    const int index = original.indexOf(shape);
    if (index >= 0) shape = reflected.at(index);
}

}  // namespace
}  // namespace path

QPointF touchPadCenter(QStringView pad)
{
    // View's TouchDrop, TouchHoldDrop and TouchSlideDrop share one
    // layout. Keep this in step with the route and its sensor lookup.
    if (pad == u"C") return {270, 270};
    if (pad.size() != 2 || !QStringView(u"ABDE").contains(pad.front())
        || pad.back() < u'1' || pad.back() > u'8') return {};
    const auto point = path::Position{pad.front().toLatin1(), pad.back().digitValue()}.point();
    return {270 + point.x() * path::kWorldScale, 270 - point.y() * path::kWorldScale};
}

int mappedLane(int lane, bool shifted, chart_transform::ChartTransformOp op)
{
    using Op = chart_transform::ChartTransformOp;
    if (lane < 1 || lane > 8) return lane;
    const int offset = shifted ? 1 : 0;
    switch (op) {
    case Op::MirrorLeftRight: return (16 + offset - lane) % 8 + 1;
    case Op::MirrorUpDown: return (12 + offset - lane) % 8 + 1;
    case Op::Rotate45Clockwise: return lane % 8 + 1;
    case Op::Rotate45CounterClockwise: return (lane + 6) % 8 + 1;
    case Op::Rotate180: return (lane + 3) % 8 + 1;
    }
    return lane;
}

bool isExtendedSlide(QStringView token)
{
    bool extended = false;
    bool shape = false;
    int depth = 0;
    for (QChar c : token) {
        if (c == u'[') ++depth;
        else if (c == u']') --depth;
        else if (!depth) {
            if (QStringView(u"ABCDEdPQKr").contains(c)) extended = true;
            if (QStringView(u"-<>^vVPQpqrszwK").contains(c)) shape = true;
            if (extended && shape) return true;
        }
    }
    return false;
}

PathResult parseExtendedSlide(QStringView token, double second, double bpm,
                              SlideTimingParser parseTiming, SlideLookup lookup)
{
    using namespace path;
    Reader reader(token);
    PathResult result;
    auto& marker = result.slide;
    marker.second = marker.availableSecond = second;
    if (!reader.read(result)) return result;
    const auto& segments = reader.segments;
    const bool touchGeometry = std::any_of(segments.cbegin(), segments.cend(),
        [](const Segment& s) { return s.usesTouchGeometry(); });
    if (!timings(reader, bpm, parseTiming, touchGeometry, result)) return result;
    setHead(reader, result);
    marker.touchSlide = touchGeometry;
    const auto& first = segments.front();
    const auto& last = segments.back();

    marker.slideDisplayKey = reader.head.text();
    for (const Segment& segment : segments) {
        marker.slideDisplayKey += segment.shape;
        if (segment.shape == u"V") marker.slideDisplayKey += segment.middle.text();
        if (segment.orbit >= 0) marker.slideDisplayKey += QString::number(segment.orbit);
        marker.slideDisplayKey += segment.end.text();
    }
    if (first.shape == u"w") {
        marker.type = QStringLiteral("wifi");
        const QString key = QString::number(marker.lane) + u'w' + QString::number(marker.endLane);
        if (!lookup || !lookup(key, &marker)) {
            fail(result, Error::Shape, first.shapeOffset);
            return result;
        }
        adjustWifi(marker, first);
        return result;
    }

    marker.type = QStringLiteral("slide");
    marker.slideTrackKey = marker.slideDisplayKey;
    const bool sharedDuration = marker.slideSegmentDurations.size() == 1;
    const bool hasCode = std::any_of(segments.cbegin(), segments.cend(),
        [](const Segment& s) { return s.isCode(); });
    // One total duration measures arc length through all joints, including
    // a mixed chain whose SlideCode sections use different sampling steps.
    Path path;
    for (const Segment& segment : segments) {
        if (!appendGeometry(path, segment, result)) return result;
        if (sharedDuration && &segment != &last) continue;
        const Segment& begin = sharedDuration ? first : segment;
        if (!publishPath(marker, path, begin, segment, hasCode, touchGeometry)) {
            fail(result, Error::Judgment, begin.shapeOffset, int(begin.shape.size()));
            return result;
        }
        path = {};
    }
    return result;
}

JudgeArc judgeArc(QStringView key)
{
    if (key.isEmpty()) return JudgeArc::None;
    // A final P9/Q9 in SlideCode uses the circular judge sprite. A
    // preceding arc in a mixed path must not affect a straight ending.
    const int k = key.lastIndexOf(u'K');
    if (k >= 0) {
        if (k < 2 || key.at(k - 1) != u'9') return JudgeArc::None;
        const auto suffix = key.mid(k + 1);
        if (suffix.isEmpty() || !path::laneDigit(suffix.front())
            || !(suffix.size() == 1 || (suffix.size() == 2 && suffix.back() == u'd')))
            return JudgeArc::None;
        int i = k - 1;
        while (i > 0 && key.at(i).isDigit()) --i;
        if (key.at(i) == u'P') return JudgeArc::CounterClockwise;
        if (key.at(i) == u'Q') return JudgeArc::Clockwise;
        return JudgeArc::None;
    }
    if (isExtendedSlide(key)) return JudgeArc::None;
    const bool upper = path::upper(key.front().digitValue());
    if (key.contains(u'<')) return upper ? JudgeArc::CounterClockwise : JudgeArc::Clockwise;
    if (key.contains(u'>')) return upper ? JudgeArc::Clockwise : JudgeArc::CounterClockwise;
    return JudgeArc::None;
}

QString localizePathError(const QString& message, bool japanese)
{
    for (const auto& item : path::diagnostics) {
        if (message == QLatin1StringView(item.english))
            return QString::fromUtf8(japanese ? item.japanese : item.chinese);
    }
    return {};
}

QString transformExtendedSlide(QStringView token, chart_transform::ChartTransformOp op)
{
    using namespace path;
    QString output = token.toString();
    const bool mirror = op == Op::MirrorLeftRight || op == Op::MirrorUpDown;
    // A fan or thunder path must end exactly four lane numbers away.
    // Reflecting just one D endpoint would invalidate that invariant.
    // Keep the entire shared-head note intact when it has no legal mirror.
    if (mirror && token.contains(u'd') && (token.contains(u'w') || token.contains(u's') || token.contains(u'z'))) {
        QString head;
        for (const auto part : token.split(u'*')) {
            const QString branch = head + part;
            Reader check(branch);
            PathResult result;
            if (!check.read(result)) return output;
            head = check.head.text();
            for (const auto& segment : std::as_const(check.segments)) {
                if ((segment.shape == u"w" || segment.shape == u"s" || segment.shape == u"z")
                    && segment.start.dZone != segment.end.dZone) return output;
            }
        }
    }

    const int star = token.indexOf(u'*');
    if (star >= 0) {
        const auto first = token.left(star);
        Reader reader(first);
        PathResult result;
        if (!reader.read(result)) return output;
        const QString head = reader.head.text();
        QString transformed = transformExtendedSlide(first, op);
        const auto branches = token.mid(star + 1).split(u'*');
        for (const auto branch : branches) {
            const auto expanded = head + branch;
            transformed += u'*';
            transformed += transformExtendedSlide(expanded, op).mid(head.size());
        }
        return transformed;
    }

    Reader reader(token);
    PathResult result;
    if (!reader.read(result)) return output;
    const auto mapDigit = [&](int index, int digit, bool shifted) {
        if (index >= 0) output[index] = QChar(u'0' + mappedLane(digit, shifted, op));
    };
    const auto mapPosition = [&](const Position& p) { mapDigit(p.digitOffset, p.lane, p.shifted()); };
    mapPosition(reader.head);
    const auto& segments = std::as_const(reader.segments);
    for (const auto& segment : segments) {
        mapPosition(segment.middle);
        mapPosition(segment.end);
        if (segment.orbit >= 0) mapDigit(segment.shapeOffset + 1, segment.orbit, true);
        for (const auto& step : segment.code)
            if (step.command != 'C') mapDigit(step.offset, step.argument, step.orbit());
        const auto start = segment.start;
        const int mappedStart = mappedLane(start.lane, start.shifted(), op);
        // '<' and '>' are absolute directions. Re-encode the physical
        // sweep when a rotation takes the start into the other half.
        const bool switchArc = start.area == 'C' || segment.end.area == 'C' ? mirror
            : (upper(start.lane) != upper(mappedStart)) != mirror;
        for (int j = segment.shapeOffset; j < segment.shapeOffset + segment.shape.size(); ++j) {
            QChar c = output.at(j);
            if (mirror) reflect(c);
            if (switchArc && (c == u'<' || c == u'>')) c = c == u'<' ? u'>' : u'<';
            output[j] = c;
        }
    }
    if (mirror) {
        // A D key mirrors about the axis itself, while normal keys mirror
        // about a gap. A legal mixed segment can thus move one lane past
        // the prefab limit. Use the equivalent SlideCode chord(s).
        for (auto it = segments.crbegin(); it != segments.crend(); ++it) {
            const auto& s = *it;
            if (s.usesTouchGeometry()) continue;
            const int begin = mappedLane(s.start.lane, s.start.shifted(), op);
            const int end = mappedLane(s.end.lane, s.end.shifted(), op);
            const int gap = interval(begin, end);
            if (s.shape == u"-" && gap < 2) output[s.shapeOffset] = u'K';
            if (s.shape == u"v" && gap == 4)
                output.replace(s.shapeOffset, 1, QStringLiteral("CK"));
            if (s.shape == u"^" && (gap == 0 || gap == 4)) {
                const int delta = (2 * (end - begin) + int(s.start.dZone) - int(s.end.dZone) + 16) % 16;
                output[s.shapeOffset] = (delta < 8) == upper(begin) ? u'>' : u'<';
            }
            if (s.shape == u"V") {
                const int turn = mappedLane(s.middle.lane, s.middle.shifted(), op);
                if (interval(begin, turn) != 2 || interval(turn, end) < 2 || !gap) {
                    output.insert(s.middle.digitOffset + 1 + int(s.middle.dZone), u'K');
                    output[s.shapeOffset] = s.middle.dZone ? u'K' : u'A';
                }
            }
        }
    }
    return output;
}

}  // namespace miacode::alpha
