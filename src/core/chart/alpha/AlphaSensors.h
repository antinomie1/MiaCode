#pragma once

#include <QPointF>
#include <QStringView>
#include <array>

namespace miacode::alpha {

inline int sensorIndex(QStringView pad)
{
    if (pad.isEmpty()) return -1;
    const auto ring = pad.front().toUpper();
    if (ring == u'C') return 16;
    if (pad.size() != 2 || pad.back() < u'1' || pad.back() > u'8') return -1;
    const int lane = pad.back().digitValue() - 1;
    switch (ring.unicode()) {
    case 'A': return lane;
    case 'B': return 8 + lane;
    case 'D': return 17 + lane;
    case 'E': return 25 + lane;
    default: return -1;
    }
}

// MajdataViewAlpha SampleScene sensor transforms (GPL-3.0), y up.
// The judgement cells use these physical centers, not the Touch sprite radii.
inline const std::array<QPointF, 33>& sensorCenters()
{
    static const auto centers = [] {
        std::array<QPointF, 33> points{{
            {55.06, 133.32}, {133.54, 54.89}, {133.63, -54.82}, {54.54, -133.257},
            {-55.53, -133.38}, {-133.55, -54.89}, {-133.25, 55.62}, {-55.94, 133.65},
            {27.515, 66.416}, {66.416, 27.515}, {66.419, -27.507}, {27.515, -66.416},
            {-27.507, -66.419}, {-66.416, -27.515}, {-66.419, 27.507}, {-27.515, 66.416},
            {0, -0.063451},
            {0, 149.97}, {106.04, 106.04}, {149.97, 0}, {106.04, -106.04},
            {0, -149.97}, {-106.04, -106.04}, {-149.97, 0}, {-106.04, 106.04},
            {0, 103.99}, {73.532, 73.532}, {103.99, 0}, {73.532, -73.532},
            {0, -103.99}, {-73.532, -73.532}, {-103.99, 0}, {-73.532, 73.532}
        }};
        for (auto& center : points) center *= 0.0295406;
        return points;
    }();
    return centers;
}

}  // namespace miacode::alpha
