#pragma once

#include <QRectF>

namespace miacode::preview::scene {

struct PreviewFrameState;
struct PreviewHeadLayerState;
class PreviewHeadRenderAssetCache;

void appendAlphaCarriers(const PreviewFrameState& state, const QRectF& playfieldRect,
                         PreviewHeadLayerState& layer, PreviewHeadRenderAssetCache* cache);

}  // namespace miacode::preview::scene
