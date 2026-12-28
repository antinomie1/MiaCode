#pragma once

#include <functional>
#include <QString>
#include <QVector>

namespace miacode::alpha {

enum class RegionKind { Comment, Stream, Meter, Background, Start, End, Invalid };

struct Region {
    RegionKind kind;
    int start;
    int end;
    int numerator = 0;
    int denominator = 0;
    int contentStart = 0;
    int contentEnd = 0;
};

// Offsets stay in the original UTF-16 document. The main clock reads only
// mainText; overlay clocks read their own spans of the original source.
struct Source {
    QString mainText;
    QVector<Region> regions;
};

QString rewriteNoteRegions(const QString& source, const std::function<QString(const QString&)>& rewrite);
Source scanSource(const QString& text);
bool usesStaggeredNotes(const QString& text);
bool hasRegions(const QString& text);
int backgroundColor(QStringView line);  // -1 reset, -2 not a colour directive
// A typist can briefly produce millions of sub-pixel measures per slot.
// Preserve their phase without enumerating an unbounded number of lines.
bool skipDenseMeasures(double& start, double target, double duration, double epsilon);
bool readMeter(QStringView line, int* numerator, int* denominator);

}  // namespace miacode::alpha
