#include "editor/AlphaCompletion.h"

#include "core/chart/alpha/AlphaCommandCatalog.h"
#include "core/chart/alpha/AlphaSyntax.h"

namespace miacode::editor {
namespace {

using alpha::Kind;

struct Parameter {
    Kind kind;
    QString command;
    QString first;
    QString option;
    int begin = 0;
    int index = 0;
    int depth = 0;
    bool quoted = false;

    bool literal() const
    {
        return quoted || (kind == Kind::Media && index == 1 && first == u"TRUE")
            || (kind == Kind::Text && (option == u"font" || (option.isEmpty() && index == 5)));
    }
};

std::optional<Parameter> parameterAt(const QString& text, int position)
{
    const int start = alpha::commandAt(text, position);
    if (start < 0) return std::nullopt;
    const int star = text.indexOf(u'*', start + 1);
    if (star <= start + 1 || star >= position) return std::nullopt;
    const auto name = text.mid(start + 1, star - start - 1).trimmed().toUpper();
    const auto kind = alpha::commandKind(name);
    if (!kind) return std::nullopt;

    Parameter field{*kind, name};
    field.begin = star + 1;
    // Count only top-level arguments. A subtitle can contain literal
    // punctuation and either endpoint of SIZE can itself be an (x,y) pair.
    for (int i = field.begin; i < position; ++i) {
        const auto ch = text.at(i);
        if (field.quoted && ch == u'\\') ++i;
        else if (ch == u'"') field.quoted = !field.quoted;
        else if (field.quoted) continue;
        else if (ch == u'(') {
            if (++field.depth == 1) {
                field.index = 0;
                field.begin = i + 1;
            }
        } else if (ch == u')') {
            --field.depth;
        } else if (field.depth > 1) {
            continue;
        } else if (ch == u'=' && field.option.isEmpty() && *kind == Kind::Text) {
            field.option = text.mid(field.begin, i - field.begin).trimmed().toLower();
            field.begin = i + 1;
        } else if ((ch == u'=' || ch == u',') && field.depth == 0 && *kind <= Kind::AngleV) {
            field.begin = i + 1;
            field.index = 0;
        } else if (ch == u',') {
            if (!field.index) field.first = text.mid(field.begin, i - field.begin).trimmed().toUpper();
            field.option.clear();
            field.begin = i + 1;
            ++field.index;
        }
    }
    return field;
}

QStringList choices(const Parameter& field, QStringView current, bool followedByComma)
{
    const auto kind = field.kind;
    const auto& command = field.command;
    const auto& first = field.first;
    const auto& option = field.option;
    const int index = field.index;
    static const QStringList times{"8:1", "16:1", "2:1", "4:1", "16:3"};
    static const QStringList switches{"True", "False"};
    if (option == u"origin") return {"TopLeft", "Center"};
    if (option == u"style") return {"Fade", "Typewriter"};
    if (option == u"transition") return times;
    if (!option.isEmpty()) return {};
    if (kind <= Kind::AngleV) {
        if (kind == Kind::Fake) return switches;
        if (kind == Kind::SpawnMode) return {"Once", "Rewind", "NULL"};
        if (kind == Kind::Bounce || index == 2) return times;
        if (index == 3) return alpha::easingNames();
        return {};
    }
    if (!index) {
        if (kind == Kind::Filter) {
            return {"True", "False", "Instant"};
        }
        if (kind == Kind::Toggle) return {"True", "False", "Default"};
        if (kind == Kind::Expand || kind == Kind::Media) return switches;
        if (kind == Kind::JudgeLine) return {"0", "1", "2", "3", "4", "False", "Default"};
        if (kind == Kind::Combo)
            return {"Combo", "Score", "Achievement", "Acc", "AccDown", "DxAcc", "DxAccDown",
                    "DxScore", "CScore", "CScoreDedxDown", "None", "Off", "Default"};
        return {};
    }
    if (kind == Kind::Expand && first == u"FALSE") return {};
    if (kind == Kind::Expand && index == 2) return {"CW", "CCW", "1", "-1"};
    if (kind == Kind::Text) {
        if (index == 7) return {"Fade", "Typewriter"};
        if (index == 10) return {"TopLeft", "Center"};
        if (index == 1 || index == 8) return times;
        return {};
    }
    if (kind == Kind::Media) {
        if (command == u"PVOVERLAY" && index == (first == u"FALSE" ? 1 : 2)) return times;
        return {};
    }
    if (kind == Kind::Filter) {
        if (command == u"FLIP" && first != u"INSTANT") return {};
        if (first == u"FALSE") return index == 1 ? times : QStringList{};
        if (command == u"VIGNETTE" && (index == 3 || (first == u"TRUE" && index == 2
            && switches.contains(current.toString(), Qt::CaseInsensitive)))) return switches;
        if (command == u"SHAKE") return index == 4 || (index == 3 && first == u"INSTANT" && !followedByComma)
            ? times : QStringList{};
        const int duration = command == u"MOVE" || command == u"TINT" ? 3 : 2;
        return index == duration ? times : QStringList{};
    }
    return index == 1 ? times : QStringList{};
}

}  // namespace

bool inAlphaLiteral(const QString& text, int position)
{
    const auto field = parameterAt(text, position);
    return field && field->literal();
}

bool completeAlphaParameter(const QString& text, const QString& input, int key, SimaiTextEditTransaction& edit)
{
    const int pos = edit.position;
    const auto field = parameterAt(text, pos);
    if (!field || field->quoted) return false;
    if (input == u"," && pos < text.size() && text.at(pos) == u',') {
        edit.position = edit.anchor = pos + 1;
        return true;
    }
    if (key != Qt::Key_Tab || field->literal() || field->depth > 1
        || (field->kind > Kind::AngleV && field->depth != 1)) return false;
    int begin = field->begin;
    while (begin < text.size() && (text.at(begin) == u' ' || text.at(begin) == u'\t')) ++begin;
    int end = qMax(pos, begin);
    while (end < text.size() && !text.at(end).isSpace()
           && !QStringView(u",()<>\"=").contains(text.at(end))) ++end;
    const bool followedByComma = end < text.size() && text.at(end) == u',';
    while (end > begin && text.at(end - 1).isSpace()) --end;
    const auto current = QStringView(text).mid(begin, end - begin);
    if (current.contains(u'"') || current.contains(u')')) return false;
    const auto items = choices(*field, current, followedByComma);
    if (items.isEmpty()) return false;
    int next = 0;
    for (int i = 0; i < items.size(); ++i) {
        if (current.compare(items[i], Qt::CaseInsensitive) == 0) {
            next = (i + 1) % items.size();
            break;
        }
    }
    edit.replacementStart = begin;
    edit.replacementEnd = end;
    edit.replacementText = items.at(next);
    edit.position = edit.anchor = begin + edit.replacementText.size();
    edit.hasEdit = true;
    return true;
}

}  // namespace miacode::editor
