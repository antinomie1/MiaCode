#pragma once

#include "core/chart/alpha/AlphaPath.h"

#include <QPair>

namespace miacode::alpha {

struct Inheritance {
    QString baseToken;
    // Each removed annotation records its offset in the stripped token
    // and its original UTF-16 length. Adjacent suffixes can share an offset.
    QVector<QPair<int, int>> annotations;
    int sourceOffset(int baseOffset) const;
    QString headImagePath;
    QVector<QString> trackImages;
    double touchRadius = -1;
    QVector<QPointF> trajectory;
    double duration = 0;
    QString error;
    int offset = 0;
    int length = 1;
};

Inheritance parseInheritance(QStringView token, double second, double bpm, SlideTimingParser parseTiming);
void applyInheritance(TimelineNoteMarker& marker, const Inheritance& inheritance, int branch);
QPointF displayTouchPoint(const TimelineNoteMarker& marker);
QString localizeInheritanceError(const QString& message, bool japanese);
QString transformInheritedNote(QStringView token, chart_transform::ChartTransformOp op);

}  // namespace miacode::alpha
