#pragma once

#include <QSize>

class QQuickWindow;
class QSGNode;
class PreviewTextureRepository;

namespace miacode::preview::scene {
struct PreviewFrameState;
}

namespace miacode::preview {

QSGNode* updateAlphaOutline(QSGNode* old, const scene::PreviewFrameState& state, QSize size,
                            PreviewTextureRepository* textures);
QSGNode* updateAlphaText(QSGNode* old, const scene::PreviewFrameState& state, QSize size,
                         QQuickWindow* window, bool centerOnly);

}  // namespace miacode::preview
