#include "core/chart/alpha/AlphaCommandCatalog.h"
#include "core/chart/alpha/AlphaSyntax.h"

#include <QSet>
#include <algorithm>
#include <cmath>
#include <utility>

namespace miacode::alpha {

QString maskCommands(QString text)
{
    if (!text.contains(u'<')) return text;
    const auto& source = std::as_const(text);
    for (int i = 0; i < text.size(); ++i) {
        if (QStringView(source).mid(i, 2) == u"||") {
            i = text.indexOf(u'\n', i);
            if (i < 0) break;
        } else if (text.at(i) == u'~') {
            const int end = decorationEnd(source, i);
            if (end >= 0) i = end;
        } else if (startsCommand(source, i)) {
            const int close = commandEnd(source, i);
            if (close < 0) continue;
            std::fill_n(text.begin() + i, close + 1 - i, u' ');
            i = close;
        }
    }
    return text;
}

int unfinishedCommandEnd(QStringView line, int start)
{
    int depth = 0;
    bool quoted = false;
    for (int i = start + 1; i < line.size(); ++i) {
        const auto ch = line.at(i);
        if (ch == u'\n' || ch == u'\r') return i;
        if (quoted && ch == u'\\') {
            ++i;
        } else if (ch == u'"') {
            quoted = !quoted;
        } else if (!quoted) {
            if (ch == u'<' || line.mid(i, 2) == u"||" || line.mid(i, 2) == u"|*") return i;
            if (ch == u'(') ++depth;
            if (ch == u')' && depth > 0) --depth;
            if (ch != u',' || depth) continue;
            // A second typed assignment is still part of the command.
            int next = i + 1;
            while (next < line.size() && (line.at(next) == u' ' || line.at(next) == u'\t')) ++next;
            const int key = next;
            while (next < line.size() && line.at(next).isLetter()) ++next;
            if (next == key) return i;
            while (next < line.size() && (line.at(next) == u' ' || line.at(next) == u'\t')) ++next;
            if (next == line.size() || line.at(next) != u'=') return i;
        }
    }
    return int(line.size());
}

int commandAt(QStringView text, int position)
{
    if (position <= 0 || position > text.size()) return -1;
    const int line = text.lastIndexOf(u'\n', position - 1) + 1;
    // A quoted subtitle or a block comment can span physical lines.
    const auto before = text.first(line);
    const int start = before.contains(u'"') || before.contains(u"|*") ? 0 : line;
    for (int i = start; i < position; ++i) {
        if (text.mid(i, 2) == u"||") {
            i = text.indexOf(u'\n', i + 2);
            if (i < 0) break;
        } else if (text.mid(i, 2) == u"|*") {
            const int close = text.indexOf(u"*|", i + 2);
            if (close < 0) break;
            i = close + 1;
        } else if (text.at(i) == u'~') {
            const int end = decorationEnd(text, i);
            if (end >= 0) i = end;
        } else if (startsCommand(text, i)) {
            const int close = commandEnd(text, i);
            const int end = close < 0 ? unfinishedCommandEnd(text, i) : close;
            if (end > position || (end == position && (close >= 0 || end == text.size()))) return i;
            i = close < 0 ? end - 1 : close;
        }
    }
    return -1;
}

QStringList chartLines(const QString& text)
{
    // A quoted subtitle can contain literal newlines. Keep the token intact
    // for line-oriented rewrites, including its original whitespace.
    if (!text.contains(u'"')) return text.split(u'\n');
    QStringList lines;
    int start = 0;
    bool comment = false;
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == u'\n') {
            lines.append(text.mid(start, i - start));
            start = i + 1;
            comment = false;
        } else if (!comment && text.at(i) == u'~') {
            const int end = decorationEnd(text, i);
            if (end >= 0) i = end;
        } else if (!comment && startsCommand(text, i)) {
            const int close = commandEnd(text, i);
            if (close >= 0) i = close;
        } else if (QStringView(text).mid(i, 2) == u"||") {
            comment = true;
        }
    }
    lines.append(text.mid(start));
    return lines;
}

int splitArguments(QStringView text, QVector<QStringView>& args)
{
    int depth = 0;
    int start = 0;
    int quoteStart = -1;
    int opening = -1;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (quoteStart >= 0 && c == u'\\') ++i;
        else if (c == u'"') quoteStart = quoteStart < 0 ? i : -1;
        else if (quoteStart >= 0) continue;
        else if (c == u'(') {
            if (depth++ == 0) opening = i;
        } else if (c == u')' && --depth < 0) return i;
        else if (c == u',' && depth == 0) {
            args.append(text.mid(start, i - start).trimmed());
            start = i + 1;
        }
    }
    if (quoteStart >= 0) return quoteStart;
    if (depth != 0) return opening;
    args.append(text.mid(start).trimmed());
    return -1;
}

namespace {

struct Definition {
    Kind kind;
    const char* name;
    const char* example;
};

constexpr Definition definitions[] = {
    {Kind::Sv, "SV", "1"}, {Kind::Hs, "HS", "1"},
    {Kind::Spawn, "SPAWN", "1.225"}, {Kind::SpawnMode, "SPAWNMODE", "Once"},
    {Kind::Destroy, "DESTROY", "4.8"}, {Kind::Bounce, "BOUNCE", "8:1"},
    {Kind::Fake, "FAKE", "True"},
    {Kind::Color, "COLOR", "FF6699"}, {Kind::ColorV, "COLORV", "FF6699"},
    {Kind::Size, "SIZE", "1.2"}, {Kind::SizeV, "SIZEV", "1.2"},
    {Kind::Alpha, "ALPHA", "0.5"}, {Kind::AlphaV, "ALPHAV", "0.5"},
    {Kind::Angle, "ANGLE", "30"}, {Kind::AngleV, "ANGLEV", "30"},
    {Kind::JLine, "JLINE", "(00BBFF,8:1)"}, {Kind::Text, "TEXT", "(\"TEXT\",2)"},
    {Kind::Expand, "JUDGELINEEXPAND", "(True,8:1,CW)"}, {Kind::JudgeLine, "JUDGELINE", "(1)"},
    {Kind::Toggle, "SHOWJUDGETEXT", "(False)"}, {Kind::Toggle, "SHOWJUDGEINFO", "(False)"},
    {Kind::Toggle, "SHOWCOMBOINFO", "(False)"}, {Kind::Combo, "COMBODISPLAY", "(Combo)"},
    {Kind::Outer, "OUTERBRIGHTNESS", "(0.8)"}, {Kind::Inner, "INNERBRIGHTNESS", "(0.45)"},
    {Kind::Filter, "GAUSSIAN", "(True,1)"}, {Kind::Filter, "NEON", "(True,1)"},
    {Kind::Filter, "TRAIL", "(True,0.5)"}, {Kind::Filter, "FADE", "(True,1)"},
    {Kind::Filter, "FLASH", "(True,1)"}, {Kind::Filter, "BRIGHTNESS", "(True,0.4)"},
    {Kind::Filter, "SATURATION", "(True,1)"}, {Kind::Filter, "CONTRAST", "(True,1)"},
    {Kind::Filter, "RAINBOW", "(True,1)"}, {Kind::Filter, "VIGNETTE", "(True,0.5)"},
    {Kind::Filter, "ZOOM", "(True,1.5)"}, {Kind::Filter, "GLITCH", "(True,0.5)"},
    {Kind::Filter, "TVNOISE", "(True,0.5)"}, {Kind::Filter, "SHATTER", "(True,0.5)"},
    {Kind::Filter, "RADIALBLUR", "(True,0.5)"}, {Kind::Filter, "RIPPLE", "(True,0.5)"},
    {Kind::Filter, "PIXELATE", "(True,0.5)"}, {Kind::Filter, "LENSDISTORT", "(True,0.5)"},
    {Kind::Filter, "SPLIT", "(True,0.5)"}, {Kind::Filter, "KALEIDOSCOPE", "(True,45)"},
    {Kind::Filter, "BLOOM", "(True,0.5)"}, {Kind::Filter, "INVERT", "(True,1)"},
    {Kind::Filter, "POSTERIZE", "(True,0.5)"}, {Kind::Filter, "HUE", "(True,180)"},
    {Kind::Filter, "TINT", "(True,FF6699,0.5)"}, {Kind::Filter, "FLIP", "(Instant,45,8:1)"},
    {Kind::Filter, "MOVE", "(True,0.1,0)"}, {Kind::Filter, "ROTATE", "(True,15)"},
    {Kind::Filter, "SHAKE", "(True,0.5,12)"},
    {Kind::Media, "AUDIO", "(True,media/voice.ogg)"},
    {Kind::Media, "PVOVERLAY", "(True,media/cutin.png)"}
};

struct Message {
    QString en, zh, ja;
};

const Message unknown{"Unknown Alpha command", "未知的 Alpha 指令", "不明な Alpha コマンドです"};
const Message syntax{"Expected <NAME*value>", "应写成 <指令名*参数>", "<コマンド名*引数> の形式で指定してください"};
const Message order{"Place commands before notes in the same slot", "指令必须写在本拍音符之前", "同じ拍のノーツより前にコマンドを置いてください"};
const Message unclosed{"Missing closing '>'", "指令缺少结尾的 '>'", "コマンドを閉じる '>' がありません"};
const Message quote{"Unclosed double quote", "双引号未闭合", "二重引用符が閉じられていません"};
const Message brackets{"Expected matching parentheses", "参数需要成对的圆括号", "引数の丸括弧が対応していません"};
const Message count{"Wrong number of arguments", "参数个数不对", "引数の数が正しくありません"};
const Message target{"Invalid target for this command", "这条指令不支持该音符类型", "このコマンドでは指定したノーツの種類を使えません"};
const Message duplicate{"Duplicate parameter", "参数重复", "引数が重複しています"};
const Message number{"Expected a finite number", "应填写有限数值", "有限の数値を指定してください"};
const Message unit{"Expected a value from 0 to 1", "数值应在 0 到 1 之间", "0～1 の値を指定してください"};
const Message duration{"Expected non-negative seconds or a beat length such as 8:1", "时长应为非负秒数或拍长（如 8:1）", "時間は 0 以上の秒数か拍長（例 8:1）で指定してください"};
const Message bounce{"BOUNCE needs a positive duration, NULL or False", "BOUNCE 需要正时长、NULL 或 False", "BOUNCE には正の時間、NULL または False を指定してください"};
const Message rgb{"Expected six hexadecimal digits (RRGGBB)", "颜色应为六位十六进制 RRGGBB", "色は 6 桁の 16 進数 RRGGBB で指定してください"};
const Message rgba{"Expected RRGGBB, RRGGBBAA or NULL", "判定线颜色应为 RRGGBB、RRGGBBAA 或 NULL", "判定線の色は RRGGBB、RRGGBBAA または NULL です"};
const Message boolean{"Expected True or False", "应填写 True 或 False", "True または False を指定してください"};
const Message toggle{"Expected True, False or Default", "应填写 True、False 或 Default", "True、False または Default を指定してください"};
const Message mode{"Expected Rewind, Once or NULL", "应填写 Rewind、Once 或 NULL", "Rewind、Once または NULL を指定してください"};
const Message easing{"Unknown easing function", "未知的渐变函数", "不明なイージング関数です"};
const Message power{"Only easein/out/inout accept a power from 0.1 to 100", "仅 easein、easeout、easeinout 可指定幂次，范围为 0.1 到 100", "指数（0.1～100）は easein、easeout、easeinout のみ指定できます"};
const Message transition{"Expected (from,to,duration,easing[,power])", "渐变应写成 (起点,终点,时长,函数[,幂次])", "変化は (開始値,終了値,時間,関数[,指数]) で指定してください"};
const Message content{"Enclose subtitle text in double quotes", "字幕内容需要用双引号包住", "字幕を二重引用符で囲んでください"};
const Message option{"Unknown TEXT option or mixed positional and named arguments", "TEXT 参数名无效，或混用了位置参数和命名参数", "TEXT の引数名が不正か、位置引数と名前付き引数が混在しています"};
const Message font{"Expected a built-in font name or font file", "请使用内置字体名或字体文件路径", "内蔵フォント名かフォントファイルを指定してください"};
const Message channel{"TEXT index must be a non-negative integer", "字幕 index 应为非负整数", "字幕の index は 0 以上の整数です"};
const Message style{"Expected Fade or Typewriter", "字幕样式应为 Fade 或 Typewriter", "字幕の表示方法は Fade または Typewriter です"};
const Message origin{"Expected TopLeft or Center", "字幕原点应为 TopLeft 或 Center", "字幕の原点は TopLeft または Center です"};
const Message direction{"Expected 1, -1, CW or CCW", "方向应为 1、-1、CW 或 CCW", "方向は 1、-1、CW または CCW です"};
const Message lineStyle{"Expected 0–4, False or Default", "判定线样式应为 0–4、False 或 Default", "判定線は 0～4、False または Default です"};
const Message combo{"Unknown combo display mode", "未知的中央显示模式", "不明な中央表示モードです"};
const Message filterMode{"Expected True, False or Instant", "滤镜模式应为 True、False 或 Instant", "効果は True、False または Instant です"};
const Message flip{"Use FLIP with (True,angle), (False) or (Instant,angle,duration)",
                   "FLIP 应写成 (True,角度)、(False) 或 (Instant,角度,时长)",
                   "FLIP には (True,角度)、(False) または (Instant,角度,時間) を指定してください"};
const Message frequency{"SHAKE frequency must be positive", "SHAKE 频率应大于零", "SHAKE の周波数は正の値です"};
const Message zoom{"Zoom must be between 0.1 and 8", "缩放倍率应在 0.1 到 8 之间", "拡大率は 0.1～8 です"};
const Message lens{"Lens distortion must be between -1 and 1", "镜头畸变强度应在 -1 到 1 之间", "歪みの強さは -1～1 です"};
const Message bloom{"Bloom must be between 0 and 4", "泛光强度应在 0 到 4 之间", "ブルームの強さは 0～4 です"};
const Message path{"Expected a relative media path with a supported extension, without '..'", "媒体路径应为相对路径，扩展名需受支持，不能含 '..'", "対応する拡張子を持ち '..' を含まない相対メディアパスを指定してください"};

using Args = QVector<QStringView>;

bool is(QStringView value, QStringView expected)
{
    return value.compare(expected, Qt::CaseInsensitive) == 0;
}

bool oneOf(QStringView value, QStringView words)
{
    for (const auto word : words.tokenize(u' '))
        if (is(value, word)) return true;
    return false;
}

QStringView unquote(QStringView text)
{
    if (text.size() >= 2 && text.startsWith(u'"') && text.endsWith(u'"'))
        return text.sliced(1, text.size() - 2);
    return text;
}

class Reader
{
public:
    QStringView token;
    double second;
    double bpm;
    Command result;
    QString name;

    bool fail(QStringView at, const Message& reason)
    {
        if (result.error.isEmpty()) {
            result.offset = at.isNull() ? 0 : int(at.data() - token.data());
            result.length = qMax(1, int(at.size()));
            result.error = reason.en;
        }
        return false;
    }

    bool split(QStringView text, Args& args)
    {
        const int at = splitArguments(text, args);
        return at < 0 || fail(text.mid(at, 1), text.at(at) == u'"' ? quote : brackets);
    }

    bool arity(const Args& args, int min, int max)
    {
        if (args.size() < min) return fail(token.last(1), count);
        if (args.size() > max) return fail(args.at(max), count);
        return true;
    }

    bool numeric(QStringView s, double& out)
    {
        bool ok = false;
        out = s.toDouble(&ok);
        return (ok && std::isfinite(out)) || fail(s, number);
    }

    bool time(QStringView s, double& out)
    {
        const int colon = s.indexOf(u':');
        bool ok = false;
        if (colon < 0) {
            out = s.toDouble(&ok);
        } else {
            const int division = s.left(colon).toInt(&ok);
            if (!ok || division <= 0 || bpm <= 0) return fail(s, duration);
            const int beats = s.mid(colon + 1).toInt(&ok);
            out = 240.0 / bpm / division * beats;
        }
        return (ok && out >= 0 && std::isfinite(out)) || fail(s, duration);
    }

    bool color(QStringView s, quint32& out, bool alpha = false)
    {
        if ((s.size() == 6 || (alpha && s.size() == 8))
            && std::all_of(s.begin(), s.end(), [](QChar c) {
                return (c >= u'0' && c <= u'9') || (c.toLower() >= u'a' && c.toLower() <= u'f');
            })) {
            out = s.toUInt(nullptr, 16);
            if (alpha && s.size() == 6) out = (out << 8) | 255;
            return true;
        }
        return fail(s, alpha ? rgba : rgb);
    }

    bool endpoint(Kind kind, QStringView s, Value& value);
    bool noteValue(QStringView s, Event& event);
    bool notes(Kind kind, QStringView body);
    bool subtitle(const Args& args, Subtitle& sub);
    bool display(const Args& args, Event& event);
    bool filter(Args args);
    bool media(Args& args, Event& event);
    void read();
};

bool Reader::endpoint(Kind kind, QStringView s, Value& value)
{
    if (kind == Kind::Color || kind == Kind::ColorV) {
        quint32 packed = 0;
        if (!color(s, packed)) return false;
        value = {double(packed >> 16), double((packed >> 8) & 255), double(packed & 255)};
        return true;
    }
    if (kind == Kind::Size || kind == Kind::SizeV) {
        if (s.startsWith(u'(') && s.endsWith(u')')) {
            Args pair;
            return split(s.sliced(1, s.size() - 2), pair) && arity(pair, 2, 2)
                && numeric(pair[0], value.x) && numeric(pair[1], value.y);
        }
        if (!numeric(s, value.x)) return false;
        value.y = value.x;
        return true;
    }
    if (!numeric(s, value.x)) return false;
    if ((kind == Kind::Alpha || kind == Kind::AlphaV) && (value.x < 0 || value.x > 1))
        return fail(s, unit);
    return true;
}

bool Reader::noteValue(QStringView s, Event& event)
{
    auto& curve = event.curve;
    const auto kind = event.kind;
    Args parts;
    if (s.startsWith(u'(') && s.endsWith(u')')) {
        if (!split(s.sliced(1, s.size() - 2), parts)) return false;
        if (parts.size() == 1) s = parts.front();
    }
    if (kind == Kind::Fake) {
        if (!oneOf(s, u"True False 0 1")) return fail(s, boolean);
        curve.to.x = is(s, u"True") || s == u"1";
    } else if ((is(s, u"NULL") && !(kind == Kind::Hs && event.target == Target::Global))
               || (kind == Kind::Bounce && is(s, u"False"))) {
        event.reset = true;
    } else if (kind == Kind::SpawnMode) {
        if (!oneOf(s, u"Once Rewind")) return fail(s, mode);
        curve.to.x = is(s, u"Once");
    } else if (kind == Kind::Bounce) {
        if (!time(s, curve.to.x) || curve.to.x <= 0) return fail(s, bounce);
    } else if (parts.size() > 1 && !((kind == Kind::Size || kind == Kind::SizeV) && parts.size() == 2)) {
        if (kind == Kind::Spawn || kind == Kind::Destroy) return fail(s, number);
        if (parts.size() < 4 || parts.size() > 5) return fail(s, transition);
        if (!endpoint(kind, parts[0], curve.from) || !endpoint(kind, parts[1], curve.to)
            || !time(parts[2], curve.duration)) return false;
        if (!easingNames().contains(parts[3].toString(), Qt::CaseInsensitive))
            return fail(parts[3], easing);
        curve.easing = parts[3].toString().toLower();
        if (parts.size() == 5 && (!curve.easing.startsWith(u"ease") || !numeric(parts[4], curve.power)
                                  || curve.power < 0.1 || curve.power > 100))
            return fail(parts[4], power);
        return true;
    } else if (!endpoint(kind, s, curve.to)) {
        return false;
    }
    curve.from = curve.to;
    return true;
}

bool Reader::notes(Kind kind, QStringView body)
{
    Args assignments;
    if (!split(body, assignments)) return false;
    static const QStringList types = {
        "", "tap", "each", "hold", "slide", "star", "break", "mine", "touch",
        "touchhold", "slidestar", "blockarea"
    };
    QSet<Target> seen;
    for (QStringView assignment : assignments) {
        Event event;
        event.kind = kind;
        event.second = second;
        const int equals = assignment.indexOf(u'=');
        if (equals >= 0) {
            const auto key = assignment.left(equals).trimmed();
            const int index = types.indexOf(is(key, u"noise") ? QStringLiteral("blockarea") : key.toString().toLower());
            if (index <= 0) return fail(key, target);
            const auto type = Target(index);
            const bool ring = kind == Kind::Spawn || kind == Kind::SpawnMode
                || kind == Kind::Destroy || kind == Kind::Bounce;
            if ((ring && (type == Target::Slide || type >= Target::Touch))
                || (type == Target::SlideStar && kind < Kind::Color)
                || (type == Target::BlockArea && (kind == Kind::Fake || kind == Kind::Angle || kind == Kind::AngleV)))
                return fail(key, target);
            if (seen.contains(type)) return fail(key, duplicate);
            seen.insert(type);
            event.target = type;
            assignment = assignment.mid(equals + 1).trimmed();
        } else if (assignments.size() != 1) {
            return fail(assignment, target);
        }
        if (!noteValue(assignment, event)) return false;
        result.events.append(event);
    }
    return true;
}

bool Reader::subtitle(const Args& args, Subtitle& sub)
{
    if (!arity(args, 1, 11)) return false;
    const auto text = args.front();
    if (text.size() < 2 || !text.startsWith(u'"') || !text.endsWith(u'"')) return fail(text, content);
    for (int i = 1; i < text.size() - 1; ++i) {
        if (text.at(i) == u'"') return fail(text.mid(i, 1), content);
        if (text.at(i) == u'\\' && (text.at(i + 1) == u'"' || text.at(i + 1) == u'\\')) ++i;
        sub.text.append(text.at(i));
    }
    static const QStringList keys{"", "", "x", "y", "size", "font", "index", "style", "transition", "color", "origin"};
    // The fifth positional field may be a filename such as "font=1.ttf".
    // An '=' inside that string is data, not a named-argument separator.
    const bool named = std::any_of(args.cbegin() + 1, args.cend(), [](QStringView s) {
        return !s.startsWith(u'"') && s.contains(u'=');
    });
    QSet<int> seen;
    for (int i = 1; i < args.size(); ++i) {
        auto s = args[i];
        int field = i;
        if (named) {
            const int equals = s.indexOf(u'=');
            if (equals < 0) {
                if (seen.contains(1)) return fail(s, option);
                field = 1;
            } else {
                const auto key = s.left(equals).trimmed();
                field = keys.indexOf(key.toString().toLower());
                if (field < 2) return fail(key, option);
                if (seen.contains(field)) return fail(key, duplicate);
                s = s.mid(equals + 1).trimmed();
            }
            seen.insert(field);
        } else if (s.isEmpty()) {
            continue;
        }
        switch (field) {
        case 1: if (!time(s, sub.duration)) return false; break;
        case 2: if (!numeric(s, sub.x)) return false; break;
        case 3: if (!numeric(s, sub.y)) return false; break;
        case 4: if (!numeric(s, sub.size)) return false; break;
        case 5: {
            s = unquote(s);
            if (s.contains(u'"') || s.contains(QChar::Null)) return fail(s, font);
            const QString compact = s.toString().remove(u' ').remove(u'-');
            if (!oneOf(compact, u"Default CascadiaMono CascadiaCode MicrosoftYaHei YaHei NotoSansSC SimSun "
                                 "DengXian NotoSerifSC GlobalMonospace Aileron Allerta")
                && !oneOf(s.right(4), u".ttf .otf .ttc")) return fail(s, font);
            sub.font = s.toString();
            break;
        }
        case 6: {
            bool ok = false;
            sub.index = s.toInt(&ok);
            if (!ok || sub.index < 0) return fail(s, channel);
            break;
        }
        case 7:
            if (!oneOf(s, u"Fade Typewriter")) return fail(s, style);
            sub.typewriter = is(s, u"Typewriter");
            break;
        case 8: if (!time(s, sub.transition)) return false; break;
        case 9: if (!color(s, sub.rgb)) return false; break;
        case 10:
            if (!oneOf(s, u"TopLeft Center")) return fail(s, origin);
            sub.centered = is(s, u"Center");
            break;
        }
    }
    return true;
}

bool Reader::display(const Args& args, Event& event)
{
    if (event.kind == Kind::Text) return subtitle(args, event.subtitle);
    const auto s = args[0];
    auto& curve = event.curve;
    const bool expand = event.kind == Kind::Expand;
    if (!arity(args, 1, expand ? (is(s, u"False") ? 1 : 3) : 2)) return false;
    if (args.size() >= 2 && !time(args[1], curve.duration)) return false;
    if (event.kind == Kind::JLine) {
        event.reset = is(s, u"NULL");
        quint32 packed = 0;
        if (!event.reset && !color(s, packed, true)) return false;
        curve.to.x = packed;
    } else if (!expand && is(s, u"Default")) {
        event.reset = true;
    } else if (event.kind == Kind::JudgeLine) {
        if (!oneOf(s, u"0 1 2 3 4 False")) return fail(s, lineStyle);
        curve.to.x = s.toInt();
    } else if (event.kind == Kind::Inner || event.kind == Kind::Outer) {
        if (!numeric(s, curve.to.x)) return false;
        if (curve.to.x < 0 || curve.to.x > 1) return fail(s, unit);
    } else if (event.kind == Kind::Combo) {
        if (!oneOf(s, u"None Off Combo Score Achievement Acc AccDown DxAcc DxAccDown DxScore CScore CScoreDedxDown"))
            return fail(s, combo);
    } else {
        if (!oneOf(s, u"True False")) return fail(s, expand ? boolean : toggle);
        curve.to.x = is(s, u"True");
        if (args.size() > 2) {
            if (!oneOf(args[2], u"1 -1 CW CCW")) return fail(args[2], direction);
            if (oneOf(args[2], u"-1 CCW")) curve.to.x = -1;
        }
    }
    return true;
}

bool Reader::filter(Args args)
{
    const bool instant = is(args[0], u"Instant");
    const bool on = is(args[0], u"True");
    const bool off = is(args[0], u"False");
    const bool shake = name == u"SHAKE";
    const bool move = name == u"MOVE";
    const bool tint = name == u"TINT";
    double value = 0;
    quint32 packed = 0;
    if (name == u"FLIP") {
        if (off) return arity(args, 1, 1);
        if (on) return arity(args, 2, 2) && numeric(args[1], value);
        if (!instant) return fail(args[0], flip);
        return arity(args, 3, 3) && numeric(args[1], value) && time(args[2], value);
    }
    if (off) return arity(args, 1, 2) && (args.size() == 1 || time(args[1], value));
    if (name == u"VIGNETTE" && ((on && args.size() == 3 && oneOf(args.last(), u"True False"))
            || args.size() == (on || instant ? 4 : 5))) {
        // Only the trailing gradient switch may be blank. The shorter
        // (True,strength,False) spelling omits the entire transition slot.
        if (!args.last().isEmpty() && !oneOf(args.last(), u"True False")) return fail(args.last(), boolean);
        args.removeLast();
    }
    if (on || instant) {
        const int required = (shake || move || tint ? 3 : 2) + int(instant);
        if (!arity(args, required, required + int(shake) + int(on))) return false;
        if (tint && !color(args[1], packed)) return false;
        if ((move || shake) && !numeric(args[2], value)) return false;
        if (shake && value <= 0) return fail(args[2], frequency);
        if (shake && args.size() > 3 + int(instant) && !args[3].isEmpty() && !numeric(args[3], value))
            return false;
        if ((instant || args.size() == (shake ? 5 : required + 1)) && !time(args.last(), value)) return false;
    } else {
        // Older envelope spelling: attack, hold, release, strength [, extra].
        if (args.size() < 4 || args[0].isEmpty()
            || (!args[0].front().isDigit() && !QStringView(u".+-").contains(args[0].front())))
            return fail(args[0], filterMode);
        if (!arity(args, move || tint ? 5 : 4, move || tint || shake ? 5 : 4)) return false;
        for (int i = 0; i < 3; ++i)
            if (!time(args[i], value)) return false;
        if (args.size() == 5) {
            if (!(tint ? color(args[4], packed) : numeric(args[4], value))) return false;
            if (shake && value <= 0) return fail(args[4], frequency);
        }
    }

    const auto strength = args[on || instant ? (tint ? 2 : 1) : 3];
    if (!numeric(strength, value)) return false;
    if (name == u"ZOOM" && (value < 0.1 || value > 8)) return fail(strength, zoom);
    if (name == u"LENSDISTORT" && (value < -1 || value > 1)) return fail(strength, lens);
    if (name == u"BLOOM" && (value < 0 || value > 4)) return fail(strength, bloom);
    if (oneOf(name, u"SHATTER RADIALBLUR RIPPLE PIXELATE SPLIT INVERT POSTERIZE")
        && (value < 0 || value > 1)) return fail(strength, unit);
    return true;
}

bool Reader::media(Args& args, Event& event)
{
    const bool audio = name == u"AUDIO";
    if (!oneOf(args[0], u"True False")) return fail(args[0], boolean);
    const bool on = is(args[0], u"True");
    const int required = on ? 2 : 1;
    if (!arity(args, required, required + int(!audio))) return false;
    if (on) {
        // Keep authored quotes in the document, but hand the same unquoted
        // relative path to the timeline, preview and export.
        const auto file = unquote(args[1]);
        args[1] = file;
        const int dot = file.lastIndexOf(u'.');
        if (dot < 1 || file.startsWith(u'/') || file.startsWith(u'\\') || file.contains(u':')
            || file.contains(u"..") || file.contains(u'"') || file.contains(u',') || file.contains(QChar::Null)
            || !oneOf(file.mid(dot + 1), audio ? u"ogg wav mp3" : u"png jpg jpeg mp4"))
            return fail(file, path);
    }
    return args.size() == required || time(args.last(), event.curve.duration);
}

void Reader::read()
{
    if (!token.endsWith(u'>') || (token.contains(u'"') && commandEnd(token, 0) < 0)) {
        int opening = -1;
        for (int i = 0; i < token.size(); ++i) {
            if (opening >= 0 && token.at(i) == u'\\') ++i;
            else if (token.at(i) == u'"') opening = opening < 0 ? i : -1;
        }
        if (opening >= 0) fail(token.mid(opening, 1), quote);
        else fail(token.left(1), unclosed);
        return;
    }
    const int star = token.indexOf(u'*');
    if (star < 2) {
        fail(token, syntax);
        return;
    }
    const auto key = token.sliced(1, star - 1).trimmed();
    if (key.isEmpty()) {
        fail(token, syntax);
        return;
    }
    name = key.toString().toUpper();
    const auto kind = commandKind(name);
    if (!kind) {
        fail(key, unknown);
        return;
    }
    const auto body = token.sliced(star + 1, token.size() - star - 2).trimmed();
    if (*kind <= Kind::AngleV) {
        notes(*kind, body);
        return;
    }
    if (!body.startsWith(u'(') || !body.endsWith(u')')) {
        fail(body, brackets);
        return;
    }
    Args args;
    if (!split(body.sliced(1, body.size() - 2), args)) return;
    Event event;
    event.second = second;
    event.kind = *kind;
    if (event.kind == Kind::Media) media(args, event);
    else if (event.kind == Kind::Filter) filter(args);
    else if (display(args, event) && event.kind < Kind::Toggle) result.events.append(event);
    if (result.error.isEmpty() && event.kind >= Kind::Toggle) {
        event.name = name;
        event.bpm = bpm;
        for (auto argument : args) event.arguments.append(argument.toString());
        result.events.append(event);
    }
}

}  // namespace

std::optional<Kind> commandKind(QStringView name)
{
    for (const auto& entry : definitions) {
        if (name.compare(QLatin1StringView(entry.name), Qt::CaseInsensitive) == 0)
            return entry.kind;
    }
    return std::nullopt;
}

const QStringList& easingNames()
{
    static const QStringList names{
        "linear", "easein", "easeout", "easeinout", "sinein", "sineout", "sineinout",
        "expoin", "expoout", "expoinout", "circin", "circout", "circinout",
        "smoothstep", "smootherstep", "backin", "backout", "backinout",
        "elasticin", "elasticout", "elasticinout", "bouncein", "bounceout", "bounceinout"
    };
    return names;
}

QStringList completions()
{
    QStringList values;
    for (const auto& entry : definitions)
        values.append(QString::fromLatin1(entry.name) + u'*' + QString::fromLatin1(entry.example) + u'>');
    return values;
}

Command parseCommand(QStringView token, double second, double bpm, bool afterNote)
{
    Reader reader{token, second, bpm, {}, {}};
    if (afterNote) reader.fail(token, order);
    else reader.read();
    if (!reader.result.error.isEmpty()) reader.result.events.clear();
    return reader.result;
}

QString localize(const QString& message, bool japanese)
{
    static const Message* const messages[] = {
        &unknown, &syntax, &order, &unclosed, &quote, &brackets, &count, &target, &duplicate,
        &number, &unit, &duration, &bounce, &rgb, &rgba, &boolean, &toggle, &mode, &easing, &power,
        &transition, &content, &option, &font, &channel, &style, &origin, &direction,
        &lineStyle, &combo, &filterMode, &flip, &frequency, &zoom, &lens, &bloom, &path
    };
    for (const auto* entry : messages) {
        if (message == entry->en)
            return japanese ? entry->ja : entry->zh;
    }
    return {};
}

}  // namespace miacode::alpha
