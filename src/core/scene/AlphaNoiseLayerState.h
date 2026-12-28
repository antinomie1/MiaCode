#pragma once

#include <QColor>
#include <QPointF>
#include <QVector>
#include <memory>

namespace miacode::preview::scene {

struct PreviewFrameState;

struct AlphaNoiseFrame {
    struct Vertex {
        QPointF point;
        QColor color;
        float shine = 0;
        bool fill = false;
    };
    struct Region {
        QVector<QPointF> polygon;
        QColor style;
    };

    double layoutScale = 1;
    QVector<Vertex> warnings;
    QVector<Region> active;
};

// One immutable frame drives warning meshes and the active post-process.
class AlphaNoiseLayerState
{
public:
    AlphaNoiseLayerState();
    ~AlphaNoiseLayerState();
    bool sync(const PreviewFrameState* state);
    std::shared_ptr<const AlphaNoiseFrame> evaluate(const PreviewFrameState& state);

private:
    struct Data;
    std::unique_ptr<Data> d;
};

}  // namespace miacode::preview::scene
