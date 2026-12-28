#include "preview/quick_scene/AlphaNoiseLayer.h"

#include "core/scene/AlphaFilterTimeline.h"
#include "core/scene/AlphaNoiseLayerState.h"
#include "preview/quick_scene/AlphaNoiseInternal.h"

#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QtQuick/private/qquickwindow_p.h>
#include <QtQuick/private/qsgadaptationlayer_p.h>
#include <QtQuick/private/qsgcontext_p.h>
#include <QtQuick/private/qsgplaintexture_p.h>

#include <array>
#include <cstring>
#include <functional>

namespace miacode::preview::scene {

namespace {

class Shader final : public QSGMaterialShader
{
public:
    explicit Shader(bool active)
    {
        const QString name = active ? QStringLiteral("AlphaNoiseComposite") : QStringLiteral("AlphaNoiseReady");
        const QString base = QStringLiteral(":/src/preview/quick_scene/shaders/") + name;
        setShaderFileName(VertexStage, base + QStringLiteral(".vert.qsb"));
        setShaderFileName(FragmentStage, base + QStringLiteral(".frag.qsb"));
    }
    bool updateUniformData(RenderState&, QSGMaterial*, QSGMaterial*) override;
    void updateSampledImage(RenderState&, int, QSGTexture**, QSGMaterial*, QSGMaterial*) override;
};

class Material final : public QSGMaterial
{
public:
    explicit Material(bool active) : active_(active)
    {
        setFlag(Blending, !active);
        setFlag(NoBatching);
        grain.setFiltering(QSGTexture::Nearest);
        grain.setImage(noise::grain());
        sources[0] = &grain;
    }

    QSGMaterialType* type() const override
    {
        static QSGMaterialType composite, ready;
        return active_ ? &composite : &ready;
    }
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override
    {
        return new Shader(active_);
    }
    int compare(const QSGMaterial* other) const override
    {
        if (other == this) return 0;
        return std::less<const QSGMaterial*>{}(this, other) ? -1 : 1;
    }

    QSGPlainTexture grain;
    std::array<QSGTexture*, 4> sources{};
    QSize size;
    float time = 0;

private:
    bool active_;
};

bool Shader::updateUniformData(RenderState& state, QSGMaterial* value, QSGMaterial*)
{
    auto* data = state.uniformData();
    const auto* m = static_cast<Material*>(value);
    const float frame[] = {float(m->size.width()), float(m->size.height()), m->time, state.opacity()};
    std::memcpy(data->data(), state.combinedMatrix().constData(), 64);
    std::memcpy(data->data() + 64, frame, sizeof(frame));
    return true;
}

void Shader::updateSampledImage(RenderState& state, int binding, QSGTexture** texture,
                                QSGMaterial* value, QSGMaterial*)
{
    *texture = static_cast<Material*>(value)->sources.at(binding - 1);
    if (*texture) (*texture)->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
}

struct Vertex {
    float x, y;
    float u, v;
    float r, g, b, a;
    float shine, fill;
};

const QSGGeometry::AttributeSet& attributes()
{
    static const QSGGeometry::Attribute list[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 2, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(2, 4, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(3, 2, QSGGeometry::FloatType)
    };
    static const QSGGeometry::AttributeSet set = {4, sizeof(Vertex), list};
    return set;
}

class WarningNode final : public QSGGeometryNode
{
public:
    WarningNode()
    {
        geometry_.setDrawingMode(QSGGeometry::DrawTriangles);
        geometry_.setVertexDataPattern(QSGGeometry::StreamPattern);
        setGeometry(&geometry_);
        setMaterial(&material_);
    }

    void update(const AlphaFilterFrame& frame, QSize size)
    {
        const auto& mesh = frame.noise->warnings;
        if (geometry_.vertexCount() != mesh.size()) geometry_.allocate(int(mesh.size()));
        auto* destination = static_cast<Vertex*>(geometry_.vertexData());
        for (const auto& v : mesh) {
            const QPointF pos = noise::stagePoint(*frame.noise, v.point, size);
            const QPointF uv = noise::screenUv(frame, v.point, size);
            *destination++ = {float(pos.x()), float(pos.y()), float(uv.x()), float(uv.y()),
                              v.color.redF(), v.color.greenF(), v.color.blueF(), v.color.alphaF(),
                              v.shine, v.fill ? 1.f : 0.f};
        }
        material_.time = float(frame.second);
        material_.size = size;
        geometry_.markVertexDataDirty();
        markDirty(DirtyGeometry | DirtyMaterial);
    }

private:
    Material material_{false};
    QSGGeometry geometry_{attributes(), 0};
};

}  // namespace

bool AlphaNoiseLayer::hasActive(const AlphaFilterFrame& frame)
{
    return frame.noise && !frame.noise->active.isEmpty();
}

QSGNode* AlphaNoiseLayer::updateNode(QSGNode* oldNode, const AlphaFilterFrame& frame, const QSize& size)
{
    if (!frame.noise || frame.noise->warnings.isEmpty() || size.isEmpty()) return nullptr;
    auto* node = oldNode ? static_cast<WarningNode*>(oldNode) : new WarningNode;
    node->update(frame, size);
    return node;
}

struct AlphaNoisePass::Data {
    QSGPlainTexture edges;
    QSGPlainTexture styles;
    QSGGeometry geometry{QSGGeometry::defaultAttributes_TexturedPoint2D(), 4};
    Material material{true};
    QSGRootNode root;
    QSGGeometryNode* node = new QSGGeometryNode();
    std::unique_ptr<QSGLayer> output;

    explicit Data(QQuickWindow* window)
    {
        edges.setFiltering(QSGTexture::Linear);
        styles.setFiltering(QSGTexture::Nearest);
        material.sources[2] = &edges;
        material.sources[3] = &styles;
        node->setGeometry(&geometry);
        node->setMaterial(&material);
        root.appendChildNode(node);
        auto* context = QQuickWindowPrivate::get(window)->context;
        output.reset(context->sceneGraphContext()->createLayer(context));
        output->setItem(&root);
        output->setLive(false);
        output->setRecursive(false);
        output->setFormat(QSGLayer::RGBA8);
        output->setHasMipmaps(false);
        output->setMirrorVertical(true);
        output->setFiltering(QSGTexture::Linear);
        output->setHorizontalWrapMode(QSGTexture::ClampToEdge);
        output->setVerticalWrapMode(QSGTexture::ClampToEdge);
    }
};

AlphaNoisePass::AlphaNoisePass(QQuickWindow* window) : d(std::make_unique<Data>(window)) {}
AlphaNoisePass::~AlphaNoisePass() = default;

QSGTexture* AlphaNoisePass::compose(QSGTexture* scene, const AlphaFilterFrame& frame,
                                   QRectF bounds, QSize pixels)
{
    if (!scene || pixels.isEmpty() || !AlphaNoiseLayer::hasActive(frame)) return scene;
    const auto masks = noise::composeMasks(frame, pixels);
    d->edges.setImage(masks.edges);
    d->styles.setImage(masks.styles);
    d->material.sources[1] = scene;
    d->material.time = float(frame.second);
    d->material.size = pixels;
    QSGGeometry::updateTexturedRectGeometry(&d->geometry, bounds, QRectF(0, 0, 1, 1));
    d->geometry.markVertexDataDirty();
    d->node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    d->output->setRect(bounds);
    d->output->setSize(pixels);
    d->output->markDirtyTexture();
    d->output->scheduleUpdate();
    d->output->updateTexture();
    return d->output.get();
}

}  // namespace miacode::preview::scene
