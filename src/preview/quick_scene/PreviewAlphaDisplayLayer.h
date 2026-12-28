#pragma once

#include "core/chart/alpha/AlphaSyntax.h"

#include <QQuickItem>
#include <QSize>

class QQuickWindow;
class QSGNode;
class PreviewTextureRepository;

namespace miacode::preview::scene {
struct PreviewFrameState;
}

namespace miacode::preview {

// View uses OnGUI and ScreenSpaceOverlay for TEXT. Keep captions in
// screen coordinates after camera transforms, TRAIL, shaders and noise.
class PreviewAlphaCaptions final : public QQuickItem
{
public:
    explicit PreviewAlphaCaptions(QQuickItem* chart);
    void setFrame(QQuickItem* source, const QVector<alpha::Event>& captions,
                  const QString& directory, double second);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    QVector<alpha::Event> captions_;
    QString directory_;
    double second_ = 0;
};

// Implemented next to the shared stage dim material.
QSGNode* updateAlphaOuterCover(QSGNode* old, const scene::PreviewFrameState& state, QSize size,
                               QPointF offset, double zoom);
QSGNode* updateAlphaOutline(QSGNode* old, const scene::PreviewFrameState& state, QSize size,
                            PreviewTextureRepository* textures);
QSGNode* updateAlphaText(QSGNode* old, const scene::PreviewFrameState& state, QSize size,
                         QQuickWindow* window, bool centerOnly);

}  // namespace miacode::preview
