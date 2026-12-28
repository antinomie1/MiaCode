#include "preview/quick_scene/PreviewAlphaFilters.h"

#include "preview/quick_scene/AlphaNoiseLayer.h"
#include "preview/quick_scene/PreviewAlphaGlass.h"

#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>
#include <QtQuick/private/qquickitem_p.h>
#include <QtQuick/private/qquickwindow_p.h>
#include <QtQuick/private/qsgadaptationlayer_p.h>
#include <QtQuick/private/qsgcontext_p.h>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>

namespace {
using miacode::preview::scene::AlphaFilterFrame;

class FilterShader final : public QSGMaterialShader
{
public:
    FilterShader()
    {
        setShaderFileName(VertexStage, QStringLiteral(":/src/preview/quick_scene/shaders/AlphaScreen.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/src/preview/quick_scene/shaders/AlphaScreen.frag.qsb"));
    }

    bool updateUniformData(RenderState&, QSGMaterial*, QSGMaterial*) override;
    void updateSampledImage(RenderState&, int, QSGTexture**, QSGMaterial*, QSGMaterial*) override;
};

class FilterMaterial final : public QSGMaterial
{
public:
    FilterMaterial()
    {
        setFlag(Blending);
        setFlag(NoBatching);
    }
    QSGMaterialType* type() const override
    {
        static QSGMaterialType type;
        return &type;
    }
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override { return new FilterShader; }
    int compare(const QSGMaterial* other) const override
    {
        return other == this ? 0 : std::less<const QSGMaterial*>{}(this, other) ? -1 : 1;
    }
    AlphaFilterFrame frame;
    QSize pixels;
    std::array<QSGTexture*, 5> textures{};
};

bool FilterShader::updateUniformData(RenderState& state, QSGMaterial* value, QSGMaterial*)
{
    const auto* material = static_cast<FilterMaterial*>(value);
    const auto& f = material->frame;
    const auto rgb = f.tintColor;
    const float parameters[] = {
        1.f / material->pixels.width(), 1.f / material->pixels.height(), float(f.second), state.opacity(),
        f.blur, f.neon, f.trail, f.bloom,
        f.brightness, f.saturation, f.contrast, f.rainbow,
        f.glitch, f.tvNoise, float(f.shake.x()), float(f.shake.y()),
        f.lensDistort, f.ripple, f.ripplePhase, f.radialBlur,
        f.split, f.pixelate, f.kaleidoscope, f.kaleidoscopeAngle,
        f.shatter, f.shatterPhase, f.invert, f.posterize,
        f.vignette, f.gradient ? 1.f : 0.f, f.hue, f.flash,
        float(rgb >> 16) / 255.f, float((rgb >> 8) & 255) / 255.f, float(rgb & 255) / 255.f, f.tintAmount
    };
    auto* data = state.uniformData();
    std::memcpy(data->data(), state.combinedMatrix().constData(), 64);
    std::memcpy(data->data() + 64, parameters, sizeof(parameters));
    return true;
}

void FilterShader::updateSampledImage(RenderState& state, int binding, QSGTexture** texture, QSGMaterial* value, QSGMaterial*)
{
    auto* material = static_cast<FilterMaterial*>(value);
    *texture = material->textures.at(binding - 1);
    if (*texture) (*texture)->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
}

using Layer = std::unique_ptr<QSGLayer>;

Layer createLayer(QQuickWindow* window, QSGNode* root, bool glass = false)
{
    auto* context = QQuickWindowPrivate::get(window)->context;
    Layer layer(context->sceneGraphContext()->createLayer(context));
    layer->setItem(root);
    layer->setLive(false);
    layer->setRecursive(false);
    layer->setFormat(glass ? QSGLayer::RGBA16F : QSGLayer::RGBA8);
    layer->setHasMipmaps(false);
    layer->setMirrorVertical(true);
    layer->setFiltering(glass ? QSGTexture::Nearest : QSGTexture::Linear);
    layer->setHorizontalWrapMode(QSGTexture::ClampToEdge);
    layer->setVerticalWrapMode(QSGTexture::ClampToEdge);
    return layer;
}

void render(QSGLayer& layer, QRectF rect, QSize pixels)
{
    layer.setRect(rect);
    layer.setSize(pixels);
    layer.markDirtyTexture();
    layer.scheduleUpdate();
    layer.updateTexture();
}

struct GlassPass {
    QSGRootNode root;
    PreviewAlphaGlass* mesh = new PreviewAlphaGlass;
    Layer layer;

    explicit GlassPass(QQuickWindow* window) : layer(createLayer(window, &root, true))
    {
        root.appendChildNode(mesh);
    }
};

struct HistoryFrame {
    QSGRootNode root;
    QSGSimpleTextureNode* copy = new QSGSimpleTextureNode;
    Layer layer;

    HistoryFrame(QQuickWindow* window, QSGTexture* scene) : layer(createLayer(window, &root))
    {
        root.appendChildNode(copy);
        copy->setTexture(scene);
        copy->setFiltering(QSGTexture::Linear);
    }
};

class FilterNode final : public QSGGeometryNode
{
public:
    FilterNode(QQuickWindow* window, QSGNode* item)
        : window_(window), source_(createLayer(window, item))
    {
        setFlag(UsePreprocess);
        setGeometry(&geometry_);
        setMaterial(&material_);
    }

    void sync(const AlphaFilterFrame& frame, QRectF bounds, quint64 generation)
    {
        const auto ratio = window_->effectiveDevicePixelRatio();
        const QSize pixels(qMax(1, qCeil(bounds.width() * ratio)), qMax(1, qCeil(bounds.height() * ratio)));
        if (pixels != material_.pixels || generation_ != generation) {
            generation_ = generation;
            lastTime_ = std::numeric_limits<double>::quiet_NaN();
            history_ = {};
        }
        if (bounds != bounds_) {
            bounds_ = bounds;
            QSGGeometry::updateTexturedRectGeometry(&geometry_, bounds, QRectF(0, 0, 1, 1));
            geometry_.markVertexDataDirty();
            markDirty(DirtyGeometry);
        }
        material_.pixels = pixels;
        material_.frame = frame;
        markDirty(DirtyMaterial);
    }

    void preprocess() override
    {
        const auto& frame = material_.frame;
        const auto pixels = material_.pixels;
        // Zoom the source viewport itself, before all sampling filters.
        QRectF rect(QPointF(), bounds_.size() / frame.zoom);
        rect.moveCenter(bounds_.center());
        render(*source_, rect, pixels);
        material_.textures[0] = source_.get();
        if (miacode::preview::scene::AlphaNoiseLayer::hasActive(frame)) {
            if (!noisePass_) noisePass_ = std::make_unique<miacode::preview::scene::AlphaNoisePass>(window_);
            material_.textures[0] = noisePass_->compose(source_.get(), frame, bounds_, pixels);
        }
        if (frame.shatter > .0001f) {
            if (!glass_) glass_ = std::make_unique<GlassPass>(window_);
            glass_->mesh->setFrame(bounds_.size(), frame.shatter, frame.shatterPhase);
            render(*glass_->layer, bounds_, pixels);
            material_.textures[4] = glass_->layer.get();
        } else {
            material_.textures[4] = source_.get();
        }
        if (frame.second != lastTime_) {
            if (!std::isfinite(lastTime_) || frame.second < lastTime_ || frame.second - lastTime_ > .25)
                seeded_ = ticks_ = 0;
            advanceTrail(frame);
            lastTime_ = frame.second;
        }
        markDirty(DirtyMaterial);
    }

private:
    void capture(int index)
    {
        auto& frame = history_[index];
        if (!frame) frame = std::make_unique<HistoryFrame>(window_, source_.get());
        frame->copy->setTexture(material_.textures[0]);
        frame->copy->setRect(bounds_);
        render(*frame->layer, bounds_, material_.pixels);
    }

    void advanceTrail(const AlphaFilterFrame& frame)
    {
        if (frame.trail <= .001f) {
            ticks_ = 0;
            if (!frame.seedTrail) seeded_ = 0;
            else if (seeded_ < 3) capture(seeded_++);
            for (int i = 1; i <= 3; ++i) material_.textures[i] = source_.get();
            return;
        }
        // Seed on the first three frames of the half-second lead-in. A seek
        // into an active trail starts with the current unfiltered image.
        while (seeded_ < 3) capture(seeded_++);
        for (int i = 0; i < 3; ++i) material_.textures[i + 1] = history_[i]->layer.get();
        if (++ticks_ < 5) return;
        // The output still samples the three previous layers this frame.
        // Copy into the spare layer, then rotate pointers for the next.
        capture(3);
        std::rotate(history_.begin(), history_.end() - 1, history_.end());
        ticks_ = 0;
    }

    QQuickWindow* window_;
    Layer source_;
    std::unique_ptr<miacode::preview::scene::AlphaNoisePass> noisePass_;
    std::unique_ptr<GlassPass> glass_;
    std::array<std::unique_ptr<HistoryFrame>, 4> history_;
    QSGGeometry geometry_{QSGGeometry::defaultAttributes_TexturedPoint2D(), 4};
    FilterMaterial material_;
    QRectF bounds_;
    quint64 generation_ = 0;
    double lastTime_ = std::numeric_limits<double>::quiet_NaN();
    int seeded_ = 0;
    int ticks_ = 0;
};
enum WarmupPass : unsigned { WarmScreen = 1, WarmTrail = 2, WarmGlass = 4 };
}  // namespace

// As in View's WarmupMaterial, issue the first draw before the effect's
// visible onset. A private miniature scene uses the real pipelines without
// touching either the displayed pixels or the live TRAIL history.
struct PreviewAlphaFilterWarmup::Sample {
    QSGRootNode source;
    QSGRootNode output;
    Layer target;

    Sample(QQuickWindow* window, unsigned passes) : target(createLayer(window, &output))
    {
        const QRectF bounds(0, 0, 8, 8);
        source.appendChildNode(new QSGSimpleRectNode(bounds, Qt::black));
        auto* filter = new FilterNode(window, &source);
        output.appendChildNode(filter);
        AlphaFilterFrame frame;
        frame.seedTrail = (passes & WarmTrail) != 0;
        if (passes & WarmGlass) frame.shatter = .1f;
        filter->sync(frame, bounds, 0);
        render(*target, bounds, QSize(8, 8));
    }
};

bool PreviewAlphaFilterWarmup::sync(const QVector<miacode::alpha::Event>& events, quint64 revision)
{
    // Keep the sample alive through submission, then release its textures.
    sample_.reset();
    if (revision_ != revision) {
        revision_ = revision;
        required_ = 0;
        for (const auto& event : events) {
            if (event.kind != miacode::alpha::Kind::Filter || event.arguments.isEmpty()
                || event.arguments.front().compare(u"False", Qt::CaseInsensitive) == 0) continue;
            if (event.name == u"MOVE" || event.name == u"FLIP" || event.name == u"ROTATE") continue;
            required_ |= WarmScreen;
            if (event.name == u"TRAIL") required_ |= WarmTrail;
            if (event.name == u"SHATTER") required_ |= WarmGlass;
        }
    }
    return (required_ & ~ready_) != 0;
}

void PreviewAlphaFilterWarmup::renderSample(QQuickWindow* window)
{
    const auto passes = required_ & ~ready_;
    if (!passes) return;
    sample_ = std::make_shared<Sample>(window, passes);
    ready_ |= passes;
}

PreviewAlphaFilters::PreviewAlphaFilters(QQuickItem* source)
    : source_(source)
{
    setParentItem(source->parentItem());
    setZ(source->z() + 0.5);
    setFlag(ItemHasContents);
    // Same source registration as Qt Quick's ShaderEffectSource. The original
    // items retain their input, layout, media bindings and presentation clock.
    QQuickItemPrivate::get(source)->refFromEffectItem(true);
}

PreviewAlphaFilters::~PreviewAlphaFilters()
{
    if (source_) QQuickItemPrivate::get(source_)->derefFromEffectItem(true);
}

void PreviewAlphaFilters::setFrame(const AlphaFilterFrame& frame, bool chartChanged)
{
    frame_ = frame;
    if (chartChanged) ++generation_;
    if (source_) {
        setPosition(source_->position());
        setSize(source_->size());
    }
    update();
}

QSGNode* PreviewAlphaFilters::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    if (!source_ || !window() || width() <= 0 || height() <= 0) {
        delete old;
        return nullptr;
    }
    auto* node = static_cast<FilterNode*>(old);
    if (!node) node = new FilterNode(window(), QQuickItemPrivate::get(source_)->itemNode());
    node->sync(frame_, boundingRect(), generation_);
    return node;
}
