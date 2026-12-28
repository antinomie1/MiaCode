#pragma once

#include "core/chart/alpha/AlphaPath.h"

namespace miacode::alpha::path {

// Geometry and judging operate in View's y-up world. Convert only when
// publishing to MiaCode's y-down 540-unit canvas.
constexpr double kJudgeRadius = 4.8;
constexpr double kWorldScale = 240.0 / kJudgeRadius;
constexpr double kBarSpacing = 0.45260405;  // View line3 guide marker pitch

struct Position {
    char area = 'K';
    int lane = 0;
    bool dZone = false;
    int digitOffset = -1;

    bool touch() const { return area != 'K'; }
    bool shifted() const { return dZone || area == 'D' || area == 'E'; }
    QPointF point() const;
    int sensor() const;
    QString text() const;
};

struct Instruction {
    char command = 'C';
    int argument = 0;
    int offset = 0;
    bool orbit() const { return command == 'P' || command == 'Q'; }
};

struct Segment {
    Position start;
    Position middle;
    Position end;
    QStringView shape;
    int shapeOffset = 0;
    int orbit = -1;
    QVector<Instruction> code;
    QStringView duration;
    int durationOffset = -1;
    int bodyOffset = -1;

    bool isCode() const { return shape.endsWith(u'K'); }
    bool isTouch() const { return start.touch() || end.touch() || middle.touch(); }
    bool usesTouchGeometry() const { return isTouch() || isCode() || orbit >= 0; }
};

struct Path {
    double length = 0;
    QVector<QPointF> points;
    QVector<double> distances;
    bool endsWithLine = false;

    void append(QPointF point);
    QPointF sample(double fraction, double* tangentDegrees = nullptr) const;
};

struct Area {
    int sensor = -1;
    int alternate = -1;
    double push = 0;
    double finish = 0;
};

enum class Error {
    Start, End, Turn, Orbit, Shape, MissingNumber, CodeNode, OrbitDirection, Concentric,
    Tangent, Judgment, HeadModifier, BodyModifier, MissingDuration, BadDuration, MixedDuration,
    TouchDuration, TouchShape, RepeatedArc, Empty, Straight, ShortArc, Opposite, LargeV, ViaCenter, Wifi
};

QString errorMessage(Error reason);
void fail(PathResult& result, Error reason, int offset, int length = 1);
bool appendGeometry(Path& path, const Segment& segment, PathResult& result);
bool publishPath(TimelineNoteMarker& marker, const Path& path, const Segment& first, const Segment& last,
                 bool slideCode, bool touchGeometry);
void adjustWifi(TimelineNoteMarker& marker, const Segment& segment);

}  // namespace miacode::alpha::path
