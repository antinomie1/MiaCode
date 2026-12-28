#pragma once

#include <QString>
#include <QStringView>

#include <algorithm>
#include <cmath>
#include <limits>

namespace miacode::simai {

// The runtime judge indexes 180 Hz ticks in a signed int. Leave room for
// the trailing judgment window before any conversion to integer ticks.
inline constexpr double kJudgeTicksPerSecond = 180.0;

inline bool fitsJudgeClock(double second)
{
    return std::isfinite(second) && second >= 0.
        && (second + 1.) * kJudgeTicksPerSecond < std::numeric_limits<int>::max();
}

namespace detail {

// MajdataCore.SlideSyntaxValidator uses one duration grammar. A Hold or
// noise zone uses only the measured length, even with a delay prefix.
inline bool readDuration(QStringView body, double bpm, bool slide, double& wait, double& length)
{
    bool ok = false;
    const int delay = body.indexOf(u"##");
    if (delay >= 0) {
        wait = body.left(delay).toDouble(&ok);
        if (!ok || !std::isfinite(wait)) return false;
        // Preserve the ordinary slide parser's negative-wait compatibility.
        // Extended slides validate the sign before delegating here.
        if (slide) wait = std::max(0., wait);
        if (!fitsJudgeClock(wait)) return false;
        body = body.mid(delay + 2);
    }

    const int hash = body.indexOf(u'#');
    if (hash == 0) {
        if (delay >= 0 || slide) return false;
    } else if (hash > 0) {
        bpm = body.left(hash).toDouble(&ok);
        if (!ok || !std::isfinite(bpm) || bpm <= 0.) return false;
    }
    if (hash >= 0) body = body.mid(hash + 1);
    if (slide && delay < 0) wait = 60. / (hash > 0 ? bpm : std::max(1., bpm));

    const int colon = body.indexOf(u':');
    if (colon >= 0) {
        if (hash == 0 || !std::isfinite(bpm) || bpm <= 0.) return false;
        const int beats = body.left(colon).toInt(&ok);
        if (!ok || beats <= 0) return false;
        const int count = body.mid(colon + 1).toInt(&ok);
        if (!ok || count < 0) return false;
        const double divisor = bpm * double(beats);
        if (!std::isfinite(divisor)) return false;
        length = 240. * double(count) / divisor;
    } else {
        // Absolute seconds need either [#seconds], [bpm#seconds] or
        // [delay##seconds]. With both delay and BPM the tail is a ratio.
        if ((delay < 0 && hash < 0) || (delay >= 0 && hash >= 0)) return false;
        length = body.toDouble(&ok);
        if (!ok) return false;
    }
    return fitsJudgeClock(length) && (!slide || (length > 0. && fitsJudgeClock(wait + length)));
}

}  // namespace detail

inline double parseHoldDurationSignature(const QString& signature, double bpm, bool* ok)
{
    double wait = 0;
    double length = 0;
    const bool valid = detail::readDuration(signature, bpm, false, wait, length);
    if (ok) *ok = valid;
    return valid ? length : 0.;
}

inline bool parseSlideWaitAndDuration(
    const QString& signature, double bpm, double* waitSecond, double* durationSecond)
{
    if (!waitSecond || !durationSecond) return false;
    *waitSecond = 0;
    *durationSecond = 0;
    return detail::readDuration(signature, bpm, true, *waitSecond, *durationSecond);
}

}  // namespace miacode::simai
