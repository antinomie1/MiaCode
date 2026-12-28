#pragma once

#include "core/chart/model/TimelineData.h"
#include "core/video/PreviewGameplayConfig.h"

#include <optional>

namespace miacode::preview::scene {

// One shared trigger for the prepared window and both firework renderers.
// A slide's head and track have independent fake / mine flags.
inline std::optional<double> fireworkTriggerSecond(const TimelineNoteMarker& marker)
{
    if (!marker.isFirework || marker.fakeHead) return std::nullopt;
    if (marker.type == u"touch") {
        return marker.second + miacode::preview_gameplay::kJudgeEffectFireworkTouchTriggerDelaySeconds;
    }
    if (marker.type == u"touch_hold") return marker.endSecond;
    if (marker.type == u"slide" || marker.type == u"wifi") {
        if (!marker.hasHeadStar || marker.headMine) return std::nullopt;
        return marker.second;
    }
    if (marker.isMine) return std::nullopt;
    if (marker.type == u"hold") return marker.endSecond;
    if (marker.type == u"tap") return marker.second;
    return std::nullopt;
}

}  // namespace miacode::preview::scene
