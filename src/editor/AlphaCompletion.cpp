#include "editor/AlphaCompletion.h"

#include "core/chart/alpha/AlphaCommandCatalog.h"
#include "core/chart/alpha/AlphaSyntax.h"

namespace miacode::editor {
namespace {

using alpha::Kind;

QStringList choices(Kind kind, const QString& command, const QString& first, int index, QStringView option)
{
    static const QStringList times{"8:1", "16:1", "2:1", "4:1", "16:3"};
    static const QStringList switches{"True", "False"};
    if (option == u"origin") return {"TopLeft", "Center"};
    if (option == u"style") return {"Fade", "Typewriter"};
    if (option == u"transition") return times;
    if (kind <= Kind::AngleV) {
        if (kind == Kind::Fake) return switches;
        if (kind == Kind::SpawnMode) return {"Once", "Rewind", "NULL"};
        if (kind == Kind::Bounce || index == 2) return times;
        if (index == 3) return {"linear", "easein", "easeout", "easeinout", "sinein", "sineout", "sineinout"};
        return {};
    }
    if (!index) {
        if (kind == Kind::Filter) {
            return {"True", "False", "Instant"};
        }
        if (kind == Kind::Toggle) return {"True", "False", "Default"};
        if (kind == Kind::Expand || kind == Kind::Media) return switches;
        if (kind == Kind::JudgeLine) return {"0", "1", "2", "3", "4", "Default"};
        if (kind == Kind::Combo)
            return {"Combo", "Score", "Achievement", "Acc", "AccDown", "DxAcc", "DxAccDown",
                    "DxScore", "CScore", "CScoreDedxDown", "None", "Default"};
        return {};
    }
    if (kind == Kind::Expand && index == 2) return {"CW", "CCW"};
    if (kind == Kind::Text) {
        if (index == 7) return {"Fade", "Typewriter"};
        if ((index == 1 || index == 8) && option.isEmpty()) return times;
        return {};
    }
    if (kind == Kind::Media) {
        if (command == u"PVOVERLAY" && index == (first == u"FALSE" ? 1 : 2)) return times;
        return {};
    }
    if (kind == Kind::Filter) {
        if (command == u"FLIP" && first != u"INSTANT") return {};
        if (first == u"FALSE") return index == 1 ? times : QStringList{};
        if (command == u"VIGNETTE" && index == 3) return switches;
        if (command == u"SHAKE") return index == 4 || (index == 3 && first == u"INSTANT")
            ? times : QStringList{};
        const int duration = command == u"MOVE" || command == u"TINT" ? 3 : 2;
        return index == duration ? times : QStringList{};
    }
    return index == 1 ? times : QStringList{};
}

}  // namespace

bool completeAlphaParameter(const QString& text, const QString& input, int key, SimaiTextEditTransaction& edit)
{
    const int pos = edit.position;
    const int start = alpha::commandAt(text, pos);
    if (start < 0) return false;
    const int star = text.indexOf(u'*', start);
    if (star <= start + 1 || star >= pos) return false;
    const auto name = text.mid(start + 1, star - start - 1).toUpper();
    const auto kind = alpha::commandKind(name);
    if (!kind) return false;

    // A quoted subtitle can itself contain commas, parentheses or '='.
    int begin = star + 1;
    int index = 0;
    QString first, option;
    bool quoted = false;
    for (int i = begin; i < pos; ++i) {
        const auto ch = text.at(i);
        if (quoted && ch == u'\\') ++i;
        else if (ch == u'"') quoted = !quoted;
        else if (quoted) continue;
        else if (ch == u'(' || ch == u'=') {
            if (ch == u'=') option = text.mid(begin, i - begin).trimmed().toLower();
            if (ch == u'(') index = 0;
            begin = i + 1;
        } else if (ch == u',') {
            if (!index) first = text.mid(begin, i - begin).trimmed().toUpper();
            option.clear();
            begin = i + 1;
            ++index;
        }
    }
    if (quoted) return false;
    if (input == u"," && pos < text.size() && text.at(pos) == u',') {
        edit.position = edit.anchor = pos + 1;
        return true;
    }
    if (key != Qt::Key_Tab) return false;
    const auto items = choices(*kind, name, first, index, option);
    if (items.isEmpty()) return false;
    while (begin < pos && text.at(begin).isSpace()) ++begin;
    int end = pos;
    while (end < text.size() && !text.at(end).isSpace()
           && !QStringView(u",()<>\"=").contains(text.at(end))) ++end;
    const auto current = QStringView(text).mid(begin, end - begin);
    if (current.contains(u'"') || current.contains(u')')) return false;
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
