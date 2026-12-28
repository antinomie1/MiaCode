#pragma once

#include "core/scene/AlphaFilterTimeline.h"

#include <QPointer>
#include <QQuickItem>

// Sibling of the original composition, so the shader sees external video,
// game layers and HUD exactly once in both the preview and export surfaces.
class PreviewAlphaFilters final : public QQuickItem
{
public:
    explicit PreviewAlphaFilters(QQuickItem* source);
    ~PreviewAlphaFilters() override;
    void setFrame(const miacode::preview::scene::AlphaFilterFrame& frame, bool chartChanged);
    const miacode::preview::scene::AlphaFilterFrame& frame() const { return frame_; }

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    QPointer<QQuickItem> source_;
    miacode::preview::scene::AlphaFilterFrame frame_;
    quint64 generation_ = 0;
};
