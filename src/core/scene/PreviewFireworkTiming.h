#pragma once

#include "core/chart/model/TimelineData.h"
#include "core/video/PreviewGameplayConfig.h"

#include <optional>

namespace miacode::preview::scene {

// One shared trigger for the prepared window and both firework renderers.
// A slide's head and track have independent fake / mine flags.
inline std::optional<double> fireworkTriggerSecond(const TimelineNoteMarker& marker)
{
    if (!marker.isFirework || marker.fakeHead || alpha::noiseMiss(marker)) return std::nullopt;
    if (marker.type == u"touch") {
        return alpha::keyJudgeSecond(marker) + miacode::preview_gameplay::kJudgeEffectFireworkTouchTriggerDelaySeconds;
    }
    if (marker.type == u"touch_hold") return alpha::holdJudgeSecond(marker);
    if (marker.type == u"slide" || marker.type == u"wifi") {
        if (!marker.hasHeadStar || marker.headMine) return std::nullopt;
        return alpha::keyJudgeSecond(marker);
    }
    if (marker.isMine) return std::nullopt;
    if (marker.type == u"hold") return alpha::holdJudgeSecond(marker);
    if (marker.type == u"tap") return alpha::keyJudgeSecond(marker);
    return std::nullopt;
}

}  // namespace miacode::preview::scene
