#pragma once

#include <QVector>
#include <algorithm>
#include <limits>

namespace miacode::preview::scene {

// Sources identify True events, including repeated starts of the same asset.
struct AlphaOverlayFrame {
    int current = -1;
    int outgoing = -1;
    double backgroundCover = 0;
    double currentAlpha = 0;
    double outgoingAlpha = 0;
};

// View fades the original PV to black separately from the two overlay
// sprites. Capture the interrupted fade at each command boundary, so a seek
// into a chain of crossfades only needs the current and previous textures.
class AlphaOverlayTimeline {
public:
    static constexpr double indefinite = std::numeric_limits<double>::infinity();

    void start(int source, double second, double transition, double duration = indefinite)
    {
        Segment segment;
        segment.second = segment.start = second;
        segment.current = source;
        segment.transition = transition;
        if (transition > 0 && !segments_.isEmpty()) {
            const auto previous = segments_.back().sample(second, true);
            segment.outgoing = previous.current;
            segment.outgoingFrom = previous.currentAlpha;
            segment.coverFrom = previous.backgroundCover;
        }
        // Natural video EOF triggers the same fade as False with the
        // transition originally requested by this True command.
        segment.stop = second + duration;
        segment.release = transition;
        segment.coverAtStop = segment.coverAt(segment.stop);
        segments_.append(segment);
    }

    void stop(double second, double transition)
    {
        if (segments_.isEmpty()) return;
        Segment segment = segments_.back();
        const auto previous = segment.sample(second, true);
        if (previous.current < 0) return;
        segment.second = segment.stop = second;
        segment.explicitStop = true;
        segment.release = transition;
        segment.coverAtStop = previous.backgroundCover;
        segments_.append(segment);
    }

    AlphaOverlayFrame frameAt(double second) const
    {
        const auto next = std::upper_bound(segments_.cbegin(), segments_.cend(), second,
            [](double time, const Segment& segment) { return time < segment.second; });
        return next == segments_.cbegin() ? AlphaOverlayFrame{} : (next - 1)->sample(second);
    }

private:
    static double progress(double elapsed, double duration)
    {
        return duration > 0 ? std::clamp(elapsed / duration, 0.0, 1.0) : 1.0;
    }

    struct Segment {
        double second = 0;
        int current = -1;
        int outgoing = -1;
        double start = 0;
        double transition = 0;
        double coverFrom = 0;
        double outgoingFrom = 0;
        double stop = indefinite;
        double release = 0;
        double coverAtStop = 0;
        bool explicitStop = false;

        double coverAt(double now) const
        {
            return coverFrom + (1 - coverFrom) * progress(now - start, transition);
        }

        AlphaOverlayFrame sample(double now, bool atCommand = false) const
        {
            // View processes a command on the final frame before testing
            // natural EOF. A False here can still supply its own transition.
            const bool atEnd = atCommand && !explicitStop && now == stop;
            if (!atEnd && now >= stop + release) return {};
            const double cover = now < stop || atEnd ? coverAt(now)
                : coverAtStop * (1 - progress(now - stop, release));
            const double replacement = outgoing < 0 ? 1 : progress(now - start, transition);
            return {current, replacement < 1 ? outgoing : -1, cover,
                    cover * replacement, outgoingFrom * (1 - replacement)};
        }
    };

    QVector<Segment> segments_;
};

}  // namespace miacode::preview::scene
