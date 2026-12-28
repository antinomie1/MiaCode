#pragma once

#include <QSGGeometryNode>
#include <QSizeF>

// Separate, depth-tested pass. XY = refracted UV, Z = reflection,
// W = transmission. The screen shader consumes the map with point sampling.
class PreviewAlphaGlass final : public QSGGeometryNode
{
public:
    PreviewAlphaGlass();
    void setFrame(QSizeF size, float strength, float phase);
};
