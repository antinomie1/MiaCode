#pragma once

#include <QImage>
#include <QPointF>

namespace miacode::preview::scene {

struct AlphaFilterFrame;

struct AlphaNoiseFrame;

namespace noise {

// Low-resolution masks are stored with a bottom-left origin, as in the View
// shaders. Qt scene textures use the opposite vertical direction.
struct Masks {
    QImage edges;
    QImage styles;
};

const QImage& grain();
Masks composeMasks(const AlphaFilterFrame& frame, QSize pixels);
QPointF screenUv(const AlphaFilterFrame& frame, QPointF point, QSize size);
QPointF stagePoint(const AlphaNoiseFrame& frame, QPointF point, QSize size);

}  // namespace noise
}  // namespace miacode::preview::scene
