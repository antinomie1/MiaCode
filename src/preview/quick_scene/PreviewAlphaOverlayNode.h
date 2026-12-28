#pragma once

#include <QSGNode>
#include <memory>

class PreviewTextureRepository;
namespace miacode::preview::scene { struct PreviewFrameState; }

// Two media surfaces (outgoing/current), below the shared brightness mask.
class PreviewAlphaOverlayNode final : public QSGNode
{
public:
    PreviewAlphaOverlayNode();
    ~PreviewAlphaOverlayNode() override;

    bool update(const miacode::preview::scene::PreviewFrameState& state,
                const QSize& renderSize, PreviewTextureRepository* textures);

private:
    struct Data;
    std::unique_ptr<Data> d;
};
