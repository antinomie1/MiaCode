#include "editor/AlphaEffectEdit.h"

#include "core/chart/alpha/AlphaCommandCatalog.h"
#include "editor/TouchPadAuthoringEdit.h"

#include <algorithm>

namespace miacode::editor {

EffectSite effectSiteAt(const QString& source, int cursor)
{
    cursor = qBound(0, cursor, int(source.size()));
    const auto slot = chartSlotAtCursor(source, cursor);
    if (!slot.valid()) return {};
    const int inside = cursor < source.size() && source[cursor] == u'<' ? cursor + 1 : cursor;
    const int start = alpha::commandAt(source, inside);
    if (start >= slot.start && start < slot.notePosition) {
        const int close = alpha::commandEnd(source, start);
        if (close >= cursor && close < slot.notePosition)
            return {start, close - start + 1, slot.second};
    }
    return {slot.notePosition, 0, slot.second};
}

SimaiTextEditResult EffectSite::replace(const QString& command) const
{
    if (!valid()) return {};
    SimaiTextEditResult edit;
    edit.consumed = true;
    auto& tx = edit.transaction;
    tx.hasEdit = true;
    tx.replacementStart = start;
    tx.replacementEnd = start + length;
    tx.replacementText = command;
    tx.anchor = tx.position = start + command.size();
    return edit;
}

QString EffectField::value(const QString& command) const
{
    const auto raw = command.mid(start, length);
    if (label == u"target") return raw.section(u'=', 0, 0).trimmed().toLower();
    if (label == u"progression") return choices.constFirst();
    if (control == u"color") return raw.left(6);
    if (!quoted) return raw;
    QString text;
    for (int i = 1; i < raw.size() - 1; ++i) {
        if (raw[i] == u'\\' && (raw[i + 1] == u'\\' || raw[i + 1] == u'"')) ++i;
        text += raw[i];
    }
    return text;
}

QString EffectField::encode(QString value, const QString& command) const
{
    if (label == u"target") return value.isEmpty() ? QString() : value + u'=';
    if (label == u"progression") {
        const auto current = QStringView(command).mid(start, length);
        if (value == u"constant" && choices.constFirst() == u"ramp") {
            QVector<QStringView> parts;
            alpha::splitArguments(current.sliced(1, current.size() - 2), parts);
            return parts.value(1).toString();
        }
        if (value == u"ramp" && choices.constFirst() == u"constant") {
            const auto key = command.section(u'*', 0, 0).mid(1).trimmed().toUpper();
            const QString base = key.startsWith(u"COLOR") ? QStringLiteral("FFFFFF")
                : key.startsWith(u"ANGLE") ? QStringLiteral("0") : QStringLiteral("1");
            return u'(' + base + u',' + current.toString() + QStringLiteral(",4:1,linear)");
        }
        return current.toString();
    }
    if (control == u"color") {
        if (value.startsWith(u'#')) value.remove(0, 1);
        if (length == 8 && value.size() == 6) value += command.mid(start + 6, 2);
        return value.toUpper();
    }
    if (quoted) {
        value.replace(u'\\', QStringLiteral("\\\\")).replace(u'"', QStringLiteral("\\\""));
        return u'"' + value + u'"';
    }
    return value;
}

QString effectTemplate(const QString& name)
{
    // Neutral completion values are useful when typing but give no visual
    // feedback in a preview. Supply a visible first setting in the panel.
    if (name == u"SV") return QStringLiteral("<SV*1.5>");
    if (name == u"HS") return QStringLiteral("<HS*2>");
    if (name == u"SHOWJUDGEINFO" || name == u"SHOWCOMBOINFO" || name == u"SHOWJUDGETEXT")
        return u'<' + name + QStringLiteral("*(True)>");
    if (name == u"JUDGELINE") return QStringLiteral("<JUDGELINE*(2)>");
    if (name == u"VIGNETTE") return QStringLiteral("<VIGNETTE*(True,0.5,0,True)>");
    if (name == u"SHAKE") return QStringLiteral("<SHAKE*(True,0.5,12,,0)>");
    if (name == u"TEXT")
        return QStringLiteral("<TEXT*(\"TEXT\",2,x=0,y=0,size=60,color=FFFFFF,origin=Center,style=Fade,transition=0.3)>");
    for (const auto& command : alpha::completions()) {
        if (command.startsWith(name + u'*')) return u'<' + command;
    }
    return {};
}

namespace {

using alpha::Kind;
using Arguments = QVector<QStringView>;

Arguments arguments(QStringView body)
{
    Arguments result;
    if (alpha::splitArguments(body, result) != -1) return {};
    return result;
}

class Fields
{
public:
    explicit Fields(const QString& command) : source(command) {}
    QVector<EffectField> make();

private:
    EffectField& add(QStringView value, const QString& label, const QString& control = QStringLiteral("text"));
    void choice(QStringView value, const QString& label, const QStringList& choices);
    void slider(QStringView value, const QString& label, double low, double high, double step = .01);
    void note(QStringView value, const QString& label);
    void caption(const Arguments& args);
    void filter(const Arguments& args);
    void display(const Arguments& args);

    QStringView source;
    QString name, target;
    Kind kind = Kind::Sv;
    QVector<EffectField> fields;
};

EffectField& Fields::add(QStringView value, const QString& label, const QString& control)
{
    auto& field = fields.emplaceBack();
    field.start = int(value.data() - source.data());
    field.length = int(value.size());
    field.control = control;
    field.label = label;
    field.target = target;
    field.quoted = value.size() >= 2 && value.startsWith(u'"') && value.endsWith(u'"');
    return field;
}

void Fields::choice(QStringView value, const QString& label, const QStringList& choices)
{
    add(value, label, QStringLiteral("choice")).choices = choices;
}

void Fields::slider(QStringView value, const QString& label, double low, double high, double step)
{
    bool ok = false;
    const auto number = value.toDouble(&ok);
    if (!ok || !qIsFinite(number)) {
        add(value, label);
        return;
    }
    auto& field = add(value, label, QStringLiteral("slider"));
    field.minimum = qMin(number, low);
    field.maximum = qMax(number, high);
    field.step = step;
}

void Fields::note(QStringView value, const QString& label)
{
    if (kind != Kind::SpawnMode && value.compare(u"NULL", Qt::CaseInsensitive) == 0) {
        add(value, label);
        return;
    }
    if (value.startsWith(u'(') && value.endsWith(u')')) {
        const auto parts = arguments(value.sliced(1, value.size() - 2));
        if (parts.size() == 1) {
            note(parts.front(), label);
        } else if (parts.size() >= 4) {
            note(parts[0], QStringLiteral("from"));
            note(parts[1], QStringLiteral("to"));
            add(parts[2], QStringLiteral("duration"));
            choice(parts[3], QStringLiteral("curve"), alpha::easingNames());
            if (parts.size() == 5) slider(parts[4], QStringLiteral("power"), .1, 10, .1);
        } else if (parts.size() == 2) {
            slider(parts[0], QStringLiteral("width"), .05, 4);
            slider(parts[1], QStringLiteral("height"), .05, 4);
        }
        return;
    }
    switch (kind) {
    case Kind::Color:
    case Kind::ColorV: add(value, label, QStringLiteral("color")); break;
    case Kind::SpawnMode: choice(value, label, {"Rewind", "Once", "NULL"}); break;
    case Kind::Fake: choice(value, label, {"True", "False", "1", "0"}); break;
    case Kind::Bounce: add(value, QStringLiteral("duration")); break;
    case Kind::Alpha:
    case Kind::AlphaV: slider(value, label, 0, 1); break;
    case Kind::Size:
    case Kind::SizeV: slider(value, label, .05, 4); break;
    case Kind::Spawn:
    case Kind::Destroy: slider(value, label, 0, 8); break;
    case Kind::Angle:
    case Kind::AngleV: slider(value, label, -180, 180, 1); break;
    default: slider(value, label, -4, 5, .05); break;
    }
}

void Fields::caption(const Arguments& args)
{
    static const QStringList keys{"caption", "duration", "x", "y", "size", "font", "index",
                                  "style", "transition", "color", "origin"};
    for (int i = 0; i < args.size(); ++i) {
        auto s = args[i];
        auto label = keys.value(i);
        if (i > 0 && std::any_of(args.cbegin() + 1, args.cend(), [](QStringView arg) {
            return !arg.startsWith(u'"') && arg.contains(u'=');
        })) label = QStringLiteral("duration");
        const int equals = s.indexOf(u'=');
        if (equals >= 0 && !s.startsWith(u'"')) {
            label = s.first(equals).trimmed().toString().toLower();
            s = s.mid(equals + 1).trimmed();
        }
        if (label == u"color" && !s.isEmpty()) add(s, label, QStringLiteral("color"));
        else if (label == u"size") slider(s, label, 8, 200, 1);
        else if (label == u"x" || label == u"y") slider(s, label, -1, 1);
        else if (label == u"origin" && !s.isEmpty()) choice(s, label, {"TopLeft", "Center"});
        else if (label == u"style" && !s.isEmpty()) choice(s, label, {"Fade", "Typewriter"});
        else add(s, label);
    }
}

void Fields::filter(const Arguments& args)
{
    const auto mode = args[0].toString().toUpper();
    const bool instant = mode == u"INSTANT";
    const bool envelope = !instant && mode != u"TRUE" && mode != u"FALSE";
    if (envelope) {
        add(args[0], QStringLiteral("attack"));
        add(args[1], QStringLiteral("duration"));
        add(args[2], QStringLiteral("release"));
    } else {
        choice(args[0], QStringLiteral("mode"), {"True", "False", "Instant"});
    }
    if (mode == u"FALSE") {
        if (args.size() > 1) add(args[1], QStringLiteral("transition"));
        return;
    }
    int i = envelope ? 3 : 1;
    if (name == u"TINT" && !envelope) add(args[i++], QStringLiteral("color"), QStringLiteral("color"));
    const auto strength = args[i++];
    if (name == u"MOVE") {
        slider(strength, QStringLiteral("x"), -1, 1);
        slider(args[i++], QStringLiteral("y"), -1, 1);
    } else if (name == u"SHAKE") {
        slider(strength, QStringLiteral("strength"), 0, 4);
        if (i < args.size()) slider(args[i++], QStringLiteral("frequency"), 1, 40, 1);
        if (!envelope && args.size() - i > int(instant))
            slider(args[i++], QStringLiteral("angle"), -180, 180, 1);
    } else if (name == u"ZOOM") {
        slider(strength, QStringLiteral("factor"), .1, 8);
    } else if (name == u"FLIP" || name == u"ROTATE" || name == u"KALEIDOSCOPE" || name == u"HUE") {
        slider(strength, QStringLiteral("angle"), -180, 180, 1);
    } else if (name == u"LENSDISTORT") {
        slider(strength, QStringLiteral("strength"), -1, 1);
    } else {
        const double high = name == u"GAUSSIAN" ? 8. : name == u"BLOOM" ? 4.
            : name == u"BRIGHTNESS" || name == u"SATURATION" || name == u"CONTRAST" ? 3. : 1.;
        slider(strength, QStringLiteral("strength"), 0, high);
    }
    if (name == u"TINT" && envelope) add(args[i++], QStringLiteral("color"), QStringLiteral("color"));
    for (; i < args.size(); ++i) {
        const auto last = args[i].toString().toUpper();
        if (name == u"VIGNETTE" && i == args.size() - 1
            && (last.isEmpty() || last == u"TRUE" || last == u"FALSE"))
            choice(args[i], QStringLiteral("soft"), {"True", "False"});
        else add(args[i], instant ? QStringLiteral("duration") : QStringLiteral("transition"));
    }
}

void Fields::display(const Arguments& args)
{
    const auto value = args[0];
    const auto key = value.toString().toUpper();
    const QString label = QStringLiteral("mode");
    if (kind == Kind::Media) {
        choice(value, label, {"True", "False"});
        if (key == u"TRUE") add(args[1], QStringLiteral("path"));
    } else if (kind == Kind::JLine) {
        if (key == u"NULL") add(value, QStringLiteral("color"));
        else add(value, QStringLiteral("color"), QStringLiteral("color"));
    } else if (kind == Kind::Expand) {
        choice(value, label, {"True", "False"});
    } else if (kind == Kind::JudgeLine) {
        choice(value, label, {"0", "1", "2", "3", "4", "False", "Default"});
    } else if (kind == Kind::Toggle) {
        choice(value, label, {"True", "False", "Default"});
    } else if (kind == Kind::Combo) {
        choice(value, label, {"None", "Off", "Combo", "Score", "Achievement", "Acc", "AccDown", "DxAcc",
                              "DxAccDown", "DxScore", "CScore", "CScoreDedxDown", "Default"});
    } else {
        slider(value, QStringLiteral("darkness"), 0, 1);
    }
    if (args.size() > (kind == Kind::Media && key == u"TRUE" ? 2 : 1)) {
        add(args[kind == Kind::Media && key == u"TRUE" ? 2 : 1], QStringLiteral("transition"));
    }
    if (kind == Kind::Expand && args.size() > 2)
        choice(args[2], QStringLiteral("direction"), {"CW", "CCW", "1", "-1"});
}

QVector<EffectField> Fields::make()
{
    const int star = source.indexOf(u'*');
    if (star < 2 || !source.endsWith(u'>')) return {};
    name = source.sliced(1, star - 1).trimmed().toString().toUpper();
    const auto type = alpha::commandKind(name);
    if (!type) return {};
    kind = *type;
    const auto body = source.sliced(star + 1, source.size() - star - 2).trimmed();
    if (kind <= Kind::AngleV) {
        const auto assignments = arguments(body);
        for (auto value : assignments) {
            const int equals = value.indexOf(u'=');
            target = equals < 0 ? QString() : value.first(equals).trimmed().toString();
            if (assignments.size() == 1) {
                // Offer only targets accepted by the parser for this command.
                const auto key = value.left(equals < 0 ? 0 : equals + 1);
                const auto raw = value.mid(equals + 1).trimmed();
                const QStringList candidates{"", "tap", "each", "hold", "slide", "star", "break", "mine",
                                             "touch", "touchhold", "slidestar", "blockarea"};
                QStringList targets;
                for (const auto& type : candidates) {
                    const auto prefix = type.isEmpty() ? type : type + u'=';
                    const QString test = u'<' + name + u'*' + prefix + raw.toString() + u'>';
                    if (alpha::parseCommand(test, 0., 120., false).error.isEmpty()) targets.append(type);
                }
                if (target.compare(u"noise", Qt::CaseInsensitive) == 0) targets.append("noise");
                target.clear();
                choice(key, QStringLiteral("target"), targets);
            }
            if (equals >= 0) value = value.mid(equals + 1).trimmed();
            if ((kind == Kind::Sv || kind == Kind::Hs || kind >= Kind::Color)
                && value.compare(u"NULL", Qt::CaseInsensitive) != 0) {
                const auto parts = value.startsWith(u'(') ? arguments(value.sliced(1, value.size() - 2)) : Arguments();
                if (parts.size() != 1) {
                    if (parts.size() >= 4) choice(value, "progression", {"ramp", "constant"});
                    else choice(value, "progression", {"constant", "ramp"});
                }
            }
            QString label = QStringLiteral("value");
            if (kind == Kind::Sv || kind == Kind::Hs || kind == Kind::Size || kind == Kind::SizeV)
                label = QStringLiteral("factor");
            if (kind == Kind::Color || kind == Kind::ColorV) label = QStringLiteral("color");
            if (kind == Kind::Alpha || kind == Kind::AlphaV) label = QStringLiteral("opacity");
            if (kind == Kind::Angle || kind == Kind::AngleV) label = QStringLiteral("angle");
            if (kind == Kind::Spawn || kind == Kind::Destroy) label = QStringLiteral("radius");
            note(value, label);
        }
    } else {
        const auto args = arguments(body.sliced(1, body.size() - 2));
        if (kind == Kind::Text) caption(args);
        else if (kind == Kind::Filter) filter(args);
        else display(args);
    }
    return fields;
}

}  // namespace

QVector<EffectField> effectFields(const QString& command)
{
    if (!alpha::parseCommand(command, 0, 120, false).error.isEmpty()) return {};
    return Fields(command).make();
}

}  // namespace miacode::editor
