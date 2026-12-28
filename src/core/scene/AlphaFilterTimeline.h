#pragma once

#include "core/chart/alpha/AlphaSyntax.h"

#include <QPointF>
#include <memory>

namespace miacode::preview::scene {

struct AlphaNoiseFrame;

struct AlphaFilterFrame {
    double second = 0;
    float zoom = 1;
    float rotation = 0;
    QPointF movement;
    bool mirrored = false;
    float mirrorAngle = 0;
    float blur = 0;
    float neon = 0;
    float trail = 0;
    bool seedTrail = false;
    float bloom = 0;
    float brightness = 0;
    float saturation = 0;
    float contrast = 0;
    float rainbow = 0;
    float glitch = 0;
    float tvNoise = 0;
    QPointF shake;
    float lensDistort = 0;
    float ripple = 0;
    float ripplePhase = 0;
    float radialBlur = 0;
    float split = 0;
    float pixelate = 0;
    float kaleidoscope = 0;
    float kaleidoscopeAngle = 0;
    float shatter = 0;
    float shatterPhase = 0;
    float invert = 0;
    float posterize = 0;
    float vignette = 0;
    bool gradient = true;
    float hue = 0;
    float flash = 0;
    quint32 tintColor = 0;
    float tintAmount = 0;
    bool composite = false;
    std::shared_ptr<const AlphaNoiseFrame> noise;
};

// All tracks are immutable after compilation. A seek and sequential playback
// use the same lookup; only the GPU TRAIL history belongs to a render session.
class AlphaFilterTimeline {
public:
    bool sync(const QVector<alpha::Event>& events);
    bool empty() const { return !data_; }
    AlphaFilterFrame frameAt(double second) const;

private:
    struct Data;
    std::shared_ptr<const Data> data_;
    QVector<alpha::Event> events_;
};

}  // namespace miacode::preview::scene
