#pragma once

#include <QStringList>
#include <QVector>

namespace miacode::alpha {

// Shared by the parser, editor (UTF-8) and chart transforms (UTF-16).
// A numeric lane after '<' belongs to a slide, not a command.
template<class Text>
bool startsCommand(const Text& text, int i)
{
    if (i < 0 || i + 1 >= text.size() || text.at(i) != '<') return false;
    while (i + 1 < text.size() && (text.at(i + 1) == ' ' || text.at(i + 1) == '\t')) ++i;
    if (i + 1 >= text.size()) return false;
    const auto c = text.at(i + 1);
    // Touch slide endpoints (A1<A3, 1<<<E5, B2<C) are not commands.
    if ((c >= 'A' && c <= 'E') || (c >= 'a' && c <= 'e')) {
        if (i + 2 >= text.size()) return false;
        const auto next = text.at(i + 2);
        if ((next >= '1' && next <= '8') || next == '[' || next == '<' || next == '>') return false;
        // A centre endpoint can also have modifiers or another segment,
        // e.g. A1<Cb[4:1] or A1<C-B5[4:1]. A command reaches '*' first.
        if (c == 'C') {
            for (int j = i + 2; j < text.size(); ++j) {
                const auto ch = text.at(j);
                if (ch == '[') return false;
                if (ch == '*' || ch == '>' || ch == '<' || ch == ',' || ch == '\n' || ch == '\r') break;
            }
        }
    }
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '*';
}

template<class Text>
int commandEnd(const Text& text, int start)
{
    bool quoted = false;
    for (int i = start + 1; i < text.size(); ++i) {
        const auto c = text.at(i);
        if (quoted && c == '\\') ++i;
        else if (c == '"') quoted = !quoted;
        else if (!quoted && c == '>') return i;
        else if (!quoted && (c == '\n' || c == '\r' || c == '<')) break;
    }
    return -1;
}

// Return the final bracket of a ~[...] decoration. A borrowed slide
// includes its own duration, and relative skin paths may contain '/'.
inline int decorationEnd(QStringView text, int i)
{
    if (text.mid(i, 2) != u"~[") return -1;
    int depth = 1;
    for (int j = i + 2; j < text.size(); ++j) {
        if (text.at(j) == u'[') ++depth;
        if (text.at(j) == u']' && --depth == 0) return j;
        if (text.at(j) == u',' || text.at(j) == u'\n') break;
    }
    return -1;
}

// Exclusive recovery boundary when commandEnd finds no closing angle bracket.
int unfinishedCommandEnd(QStringView line, int start);
QString maskCommands(QString text);
int commandAt(QStringView text, int position);
QStringList chartLines(const QString& text);
// Append trimmed arguments and return the unmatched bracket/quote or -1.
int splitArguments(QStringView text, QVector<QStringView>& result);
QStringList completions();

enum class Kind {
    Sv, Hs, Spawn, SpawnMode, Destroy, Bounce, Fake,
    Color, ColorV, Size, SizeV, Alpha, AlphaV, Angle, AngleV,
    Text, JLine, JudgeLine, Expand, Outer, Inner,
    Toggle, Combo, Filter, Media
};

enum class Target {
    Global, Tap, Each, Hold, Slide, Star, Break, Mine, Touch, TouchHold,
    SlideStar, BlockArea, Count
};

struct Value {
    double x = 0, y = 0, z = 0;
};

struct Curve {
    Value from;
    Value to;
    double duration = 0;
    QString easing;
    double power = 2;
};

struct Subtitle {
    QString text;
    QString font;
    int index = 0;
    double duration = -1;
    double transition = 0;
    double x = 0, y = 0, size = 0;
    bool typewriter = false;
    bool centered = false;
    quint32 rgb = 0xffffff;
};

// One event per assignment, in source order. All times are chart seconds.
struct Event {
    Kind kind = Kind::Sv;
    int stream = 0;
    int sourceLine = 1;
    int sourceColumn = 1;
    double bpm = 120;
    QString name;
    QStringList arguments;
    Target target = Target::Global;
    double second = 0;
    bool reset = false;
    Curve curve;
    Subtitle subtitle;
};

struct Command {
    QVector<Event> events;
    QString error;
    int offset = 0;
    int length = 1;
};

Command parseCommand(QStringView token, double second, double bpm, bool afterNote = false);
QString localize(const QString& message, bool japanese);

}  // namespace miacode::alpha
