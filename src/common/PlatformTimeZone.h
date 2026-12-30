#pragma once
#include <QTimeZone>
#include <QString>

namespace miacode::platform {
inline QTimeZone systemTimeZone()
{
#if QT_CONFIG(timezone)
    return QTimeZone::systemTimeZone();
#else
    return QTimeZone(QTimeZone::LocalTime);
#endif
}
inline QString systemTimeZoneId()
{
#if QT_CONFIG(timezone)
    return QString::fromUtf8(QTimeZone::systemTimeZoneId());
#else
    return QStringLiteral("system");
#endif
}
inline QTimeZone namedTimeZone(const QString& name)
{
#if QT_CONFIG(timezone)
    return QTimeZone(name.toUtf8());
#else
    // Without an IANA database Qt still handles the local browser clock and UTC.
    if (name == QStringLiteral("system")) return systemTimeZone();
    if (name == QStringLiteral("UTC") || name == QStringLiteral("Etc/UTC")) return QTimeZone(QTimeZone::UTC);
    return QTimeZone();
#endif
}
}
