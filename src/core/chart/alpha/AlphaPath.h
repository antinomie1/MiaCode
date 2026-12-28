#pragma once

#include "core/chart/model/TimelineData.h"
#include "core/chart/transform/ChartBatchTransform.h"

#include <QStringView>
#include <optional>

namespace miacode::alpha {

// A touch-start slide has a real touch head instead of a ring star. The
// markers share a source span but belong to different scoring / SFX paths.
struct PathResult {
    TimelineNoteMarker slide;
    std::optional<TimelineNoteMarker> touchHead;
    QString error;
    int offset = 0;
    int length = 1;
};

using SlideTimingParser = bool (*)(const QString&, double, double*, double*);
using SlideLookup = bool (*)(const QString&, TimelineNoteMarker*);

// Sensor identities distinguish a key from its D neighbour and a
// touch-start slide from a ring slide with the same numeric position.
QPointF touchPadCenter(QStringView pad);
int startSensor(const TimelineNoteMarker& marker);
int endSensor(const TimelineNoteMarker& marker);
QString sensorPad(int sensor);
enum class JudgeArc { None, Clockwise, CounterClockwise };
JudgeArc judgeArc(QStringView segmentKey);

bool isExtendedSlide(QStringView token);
PathResult parseExtendedSlide(QStringView token, double second, double bpm,
                              SlideTimingParser parseTiming, SlideLookup lookup = nullptr);
QString localizePathError(const QString& message, bool japanese);
int mappedLane(int lane, bool shifted, chart_transform::ChartTransformOp op);
QString transformExtendedSlide(QStringView token, chart_transform::ChartTransformOp op);

}  // namespace miacode::alpha
