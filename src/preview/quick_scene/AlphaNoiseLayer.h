#pragma once

#include <QRectF>
#include <memory>

class QQuickWindow;
class QSGNode;
class QSGTexture;

namespace miacode::preview::scene {

struct AlphaFilterFrame;

class AlphaNoiseLayer
{
public:
    static bool hasActive(const AlphaFilterFrame& frame);
    static QSGNode* updateNode(QSGNode* oldNode, const AlphaFilterFrame& frame, const QSize& size);
};

class AlphaNoisePass
{
public:
    explicit AlphaNoisePass(QQuickWindow* window);
    ~AlphaNoisePass();
    QSGTexture* compose(QSGTexture* scene, const AlphaFilterFrame& frame, QRectF bounds, QSize pixels);

private:
    struct Data;
    std::unique_ptr<Data> d;
};

}  // namespace miacode::preview::scene
