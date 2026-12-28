#pragma once

#include "core/chart/alpha/AlphaPath.h"

namespace miacode::alpha {

struct Inheritance {
    QString baseToken;
    QString headImagePath;
    QString trackImagePath;
    double touchRadius = -1;
    QVector<QPointF> trajectory;
    double duration = 0;
    QString error;
    int offset = 0;
    int length = 1;
};

Inheritance parseInheritance(QStringView token, double second, double bpm, SlideTimingParser parseTiming);
void applyInheritance(TimelineNoteMarker& marker, const Inheritance& inheritance);
QPointF displayTouchPoint(const TimelineNoteMarker& marker);
QString localizeInheritanceError(const QString& message, bool japanese);
QString transformInheritedNote(QStringView token, chart_transform::ChartTransformOp op);

}  // namespace miacode::alpha
