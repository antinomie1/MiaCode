#pragma once

#include <QPointF>
#include <QRectF>
#include <QString>

#include "core/chart/model/TimelineData.h"

namespace miacode::preview::scene {

// D keys sit halfway before their A neighbours. 1d is at 12 o'clock.
QPointF laneUnitVector(int lane, bool dZone = false);
QPointF mapLogicalPointToRect(const QPointF& logicalPoint, const QRectF& targetRect);
qreal mapLogicalLengthToRect(qreal logicalLength, const QRectF& targetRect);
int wrappedLane(int lane);
QString padTokenForRing(QChar ring, int lane);
QPointF touchPadLogicalPoint(QChar ring, int lane);
QPointF touchPadLogicalPoint(const QString& padToken);
QString touchPadTokenAtLogicalPoint(const QPointF& logicalPoint);
QString visualNoteTokenAtLogicalPoint(const QPointF& logicalPoint);
qreal laneRotationDegrees(int lane, bool dZone = false);
qreal laneRotationDegreesForIndex(qreal laneIndex);
quint64 touchPointKey(const QPointF& point);
quint64 touchRegionKey(const TimelineNoteMarker& marker);

}  // namespace miacode::preview::scene
