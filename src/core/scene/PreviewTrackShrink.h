#pragma once

#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewFrameState.h"
#include "core/video/PreviewGameplayConfig.h"

#include <QVarLengthArray>

#include <algorithm>
#include <cmath>

namespace miacode::preview::scene {

// SlideBase.Shrink (MajdataPlayAlpha, GPL-3.0) uses the song time of
// each HideBar call. Reconstruct that time from the same erasure rule
// used for drawing so a seek, pause or export needs no preceding frame.
class PreviewTrackShrink
{
public:
    PreviewTrackShrink(const PreviewFrameState& state, const TimelineNoteMarker& marker, double slideSecond)
        : state_(state), marker_(marker), now_(state.playheadSeconds), slideSecond_(slideSecond)
    {
        if (state.alphaScene)
            boundaries_ = alphaSlideTimeBoundaries(state, marker, now_ - duration, now_);
    }

    // Return the cut for fully erased arrows. Only the still-shrinking
    // arrows need scale values, stored newest (highest index) first.
    template<class HiddenAt>
    int trim(int count, const HiddenAt& hiddenAt, bool uniformTime = false)
    {
        sizes_.clear();
        cursor_ = count;
        const auto sample = [&](double time) {
            if (time >= marker_.endSecond) return count;
            if (marker_.fakeTrack) return 0;
            const double slideTime = time == now_ ? slideSecond_
                : state_.alphaScene ? alphaSlideSecondAt(state_, marker_, time) : time;
            return std::clamp(hiddenAt(slideTime), 0, count);
        };
        hidden_ = sample(now_);
        if (hidden_ == 0) return 0;

        int left = hidden_;
        if (uniformTime && !state_.alphaScene && !marker_.fakeTrack) {
            // Ordinary slides have an exact inverse and need no search.
            const double step = std::max(.001, marker_.endSecond - marker_.slideTraceSecond) / count;
            for (; left > 0; --left) {
                const double traced = std::min(marker_.endSecond, marker_.slideTraceSecond + step * left);
                if (traced <= now_ - duration) break;
                sizes_.append(std::clamp(1. - (now_ - traced) / duration, 0., 1.));
            }
            return left;
        }

        double end = now_;
        // Work backwards over monotone portions of the last 150 ms.
        // An arrow crossed again after a rewind uses its latest crossing.
        const auto visit = [&](double start) {
            const int previous = sample(start);
            while (previous < left) {
                double lo = start, hi = end;
                int before = previous;
                // 18 bisections resolve a whole window to under 1 us.
                for (int i = 0; i < 18; ++i) {
                    const double mid = (lo + hi) * .5;
                    const int cut = sample(mid);
                    if (cut < left) {
                        lo = mid;
                        before = cut;
                    } else {
                        hi = mid;
                    }
                }
                const double size = std::clamp(1. - (now_ - hi) / duration, 0., 1.);
                // One checkpoint can erase many arrows simultaneously.
                while (left > before) {
                    sizes_.append(size);
                    --left;
                }
                end = lo;
            }
            end = start;
        };
        for (auto it = boundaries_.crbegin(); left > 0 && it != boundaries_.crend(); ++it)
            visit(*it);
        if (left > 0) visit(now_ - duration);
        return left;
    }

    // Areas are drawn from the tail towards the head. Stock slides
    // additionally store the points within each area in reverse order.
    int takeArea(int count) { return cursor_ -= count; }
    double scale(int ordinal) const
    {
        if (!hidden_ || ordinal >= hidden_) return 1.;
        const int index = hidden_ - 1 - ordinal;
        return index < sizes_.size() ? sizes_.at(index) : 0.;
    }

private:
    static constexpr double duration = miacode::preview_gameplay::kSlideShrinkDurationSeconds;
    const PreviewFrameState& state_;
    const TimelineNoteMarker& marker_;
    const double now_;
    const double slideSecond_;
    QVector<double> boundaries_;
    QVarLengthArray<double, 32> sizes_;
    int hidden_ = 0;
    int cursor_ = 0;
};

}  // namespace miacode::preview::scene
