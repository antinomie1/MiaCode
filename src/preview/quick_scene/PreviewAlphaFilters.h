#pragma once

#include "core/scene/AlphaFilterTimeline.h"

#include <QPointer>
#include <QQuickItem>
#include <memory>
#include <optional>

// Render-thread state owned by the scene graph, so invalidating the graphics
// context also invalidates any previously warmed materials.
class PreviewAlphaFilterWarmup
{
public:
    bool sync(const QVector<miacode::alpha::Event>& events, quint64 revision);
    void renderSample(QQuickWindow* window);

private:
    struct Sample;
    std::shared_ptr<Sample> sample_;
    std::optional<quint64> revision_;
    unsigned required_ = 0;
    unsigned ready_ = 0;
};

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
