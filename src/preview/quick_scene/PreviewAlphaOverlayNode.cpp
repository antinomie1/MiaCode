#include "preview/quick_scene/PreviewAlphaOverlayNode.h"

#include "core/chart/alpha/AlphaMedia.h"
#include "core/scene/AlphaOverlayTimeline.h"
#include "core/scene/PreviewFrameState.h"
#include "core/scene/PreviewSceneGeometry.h"
#include "preview/quick_scene/PreviewTextureRepository.h"
#ifdef MIACODE_PREVIEW_FRAME_READER
#include "preview/quick_scene/StageMediaFrameReader.h"
#endif

#include <QElapsedTimer>
#include <QHash>
#include <QImageReader>
#include <QSGOpacityNode>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {

using miacode::alpha::Event;
using miacode::preview::scene::PreviewFrameState;
using miacode::preview::scene::AlphaOverlayFrame;
using miacode::preview::scene::AlphaOverlayTimeline;

bool isOverlay(const Event& event)
{
    return event.kind == miacode::alpha::Kind::Media && event.name == u"PVOVERLAY"
        && !event.arguments.isEmpty();
}

bool enabled(const Event& event)
{
    return event.arguments.size() >= 2 && event.arguments.front().compare(u"True", Qt::CaseInsensitive) == 0;
}

struct Asset {
    miacode::alpha::MediaAsset file;
    double duration = -1;
    bool movie = false;

    bool refresh(const QString& directory, const QString& relative)
    {
        const auto latest = miacode::alpha::mediaAsset(directory, relative);
        if (latest == file) return false;
        file = latest;
        duration = -1;
        movie = relative.endsWith(u".mp4", Qt::CaseInsensitive);
        if (file.path.isEmpty()) return true;
        if (!movie) duration = AlphaOverlayTimeline::indefinite;
#ifdef MIACODE_PREVIEW_FRAME_READER
        else {
            duration = StageMediaFrameReader::localMp4Duration(file.path);
            if (duration == 0) duration = AlphaOverlayTimeline::indefinite;
        }
#endif
        return true;
    }
};

// Two True commands can restart the same file while it is fading out.
// Keep separate readers for the two visible events, even for a shared path.
struct Source {
    int cue = -1;
    QImage frame;
#ifdef MIACODE_PREVIEW_FRAME_READER
    std::unique_ptr<StageMediaFrameReader> movie;
#endif

    bool load(const Asset& asset, const QString& relative, int index, const QSize& size)
    {
        *this = Source();
        cue = index;
        if (!asset.movie) {
            const auto format = relative.endsWith(u".png", Qt::CaseInsensitive)
                ? QByteArrayLiteral("png") : QByteArrayLiteral("jpeg");
            QImageReader image(asset.file.path, format);
            image.setAutoDetectImageFormat(false);
            image.setAutoTransform(true);
            frame = image.read();
            return !frame.isNull();
        }
#ifdef MIACODE_PREVIEW_FRAME_READER
        QString error;
        movie = std::make_unique<StageMediaFrameReader>();
        return movie->open(asset.file.path, size, &error, true);
#else
        Q_UNUSED(size);
        return false;
#endif
    }

    void sample(double elapsed, double activeUntil)
    {
#ifdef MIACODE_PREVIEW_FRAME_READER
        if (!movie) return;
        // During an EOF fade View restarts a stopped active video. Once it
        // becomes the outgoing sprite, it can finish but won't restart again.
        const double duration = movie->durationSeconds();
        if (duration > 0) {
            const double restarts = std::floor(std::min(elapsed, activeUntil) / duration);
            elapsed = std::min(elapsed - restarts * duration, duration - 0.000001);
        }
        QString error;
        frame = movie->frameAt(std::max(0.0, elapsed), &error);
#else
        Q_UNUSED(elapsed);
        Q_UNUSED(activeUntil);
#endif
    }
};

struct Plane : public QSGOpacityNode {
    explicit Plane(QString slotName) : slot(std::move(slotName)) {}
    QString slot;
    QSGSimpleTextureNode* sprite = nullptr;

    void clear(PreviewTextureRepository* textures)
    {
        if (!sprite) return;
        removeChildNode(sprite);
        delete sprite;
        sprite = nullptr;
        textures->releaseRetainedTexture(slot);
    }

    void draw(const QImage& image, double alpha, const QRectF& stage,
              PreviewBackgroundScaleMode scale, PreviewTextureRepository* textures)
    {
        if (image.isNull() || alpha <= 0) {
            clear(textures);
            return;
        }
        auto* texture = textures->retainedTextureForImage(slot, image);
        if (!texture) {
            clear(textures);
            return;
        }
        if (!sprite) {
            sprite = new QSGSimpleTextureNode();
            sprite->setOwnsTexture(false);
            sprite->setFiltering(QSGTexture::Linear);
            appendChildNode(sprite);
        }
        // View's default overlay fit follows height, even for portrait
        // media. Keep explicit MiaCode fit modes available to the editor.
        if (scale == PreviewBackgroundScaleMode::FillCrop
            && image.width() * stage.height() < image.height() * stage.width())
            scale = PreviewBackgroundScaleMode::FitContain;
        const auto placement = miacode::preview::scene::mediaPlacement(image.size(), stage, scale);
        sprite->setTexture(texture);
        sprite->setSourceRect(placement.sourceRect);
        sprite->setRect(placement.targetRect);
        setOpacity(alpha);
    }
};

}  // namespace

struct PreviewAlphaOverlayNode::Data {
    QVector<Event> events;
    AlphaOverlayTimeline timeline;
    QHash<QString, Asset> assets;
    QElapsedTimer stampTimer;
    QString directory;
    QSize size;
    Source current;
    Source outgoing;
    QSGSimpleRectNode* shade = nullptr;
    Plane* front = nullptr;
    Plane* back = nullptr;

    void rebuild()
    {
        timeline = {};
        current = {};
        outgoing = {};
        for (int i = 0; i < events.size(); ++i) {
            const Event& event = events.at(i);
            if (!isOverlay(event)) continue;
            if (!enabled(event)) {
                timeline.stop(event.second, event.curve.duration);
                continue;
            }
            const auto asset = assets.constFind(event.arguments.at(1));
            if (asset != assets.cend() && asset->duration > 0)
                timeline.start(i, event.second, event.curve.duration, asset->duration);
        }
    }

    void sync(const PreviewFrameState& state)
    {
        const bool changed = events.constData() != state.alphaEvents.constData()
            || directory != state.chartDirectory;
        if (changed) {
            events = state.alphaEvents;
            directory = state.chartDirectory;
            assets.clear();
            for (const auto& event : std::as_const(events)) {
                if (isOverlay(event) && enabled(event)) assets.insert(event.arguments.at(1), Asset{});
            }
        } else if (assets.isEmpty() || !stampTimer.hasExpired(500)) {
            return;
        }
        // Same-name replacements or a previously missing asset should be
        // picked up without reopening the chart. Never stat on every frame.
        bool reload = changed;
        for (auto it = assets.begin(); it != assets.end(); ++it)
            reload |= it->refresh(directory, it.key());
        stampTimer.start();
        if (reload) rebuild();
    }

    bool prepare(Source& source, int index, double now, double replacedAt)
    {
        const auto& event = events.at(index);
        const auto& relative = event.arguments.at(1);
        auto& asset = assets[relative];
        if (source.cue != index
            && (miacode::alpha::mediaFile(directory, relative) != asset.file.path
                || !source.load(asset, relative, index, size))) {
            // A corrupt replacement, like a missing one, leaves the previous
            // overlay in place. Remove it from the timeline until rewritten.
            asset.duration = -1;
            rebuild();
            return false;
        }
        source.sample(now - event.second, replacedAt - event.second);
        if (source.frame.isNull()) {
            asset.duration = -1;
            rebuild();
            return false;
        }
#ifdef MIACODE_PREVIEW_FRAME_READER
        if (source.movie && source.movie->durationSeconds() > 0
            && !qFuzzyCompare(asset.duration, source.movie->durationSeconds())) {
            asset.duration = source.movie->durationSeconds();
            rebuild();
            return false;
        }
#endif
        return true;
    }

    void hide(PreviewTextureRepository* textures)
    {
        if (current.cue >= 0) current = {};
        if (outgoing.cue >= 0) outgoing = {};
        if (!shade) return;
        shade->setColor(Qt::transparent);
        front->clear(textures);
        back->clear(textures);
    }
};

PreviewAlphaOverlayNode::PreviewAlphaOverlayNode() : d(std::make_unique<Data>()) {}
PreviewAlphaOverlayNode::~PreviewAlphaOverlayNode() = default;

bool PreviewAlphaOverlayNode::update(const PreviewFrameState& state, const QSize& renderSize,
                                     PreviewTextureRepository* textures)
{
    if (!textures) return false;
    d->sync(state);
    if (d->size != renderSize) {
        d->size = renderSize;
        d->current = {};
        d->outgoing = {};
    }
    const double now = state.playheadSeconds;
    AlphaOverlayFrame alpha;
    // An asset may fail to decode or reveal its duration at EOF. In that
    // case prepare() has rebuilt the timeline; reselect at the same time.
    for (;;) {
        alpha = d->timeline.frameAt(now);
        if (alpha.current < 0) {
            d->hide(textures);
            return false;
        }
        if (d->current.cue != alpha.current
            && (d->outgoing.cue == alpha.current || d->current.cue == alpha.outgoing))
            std::swap(d->current, d->outgoing);
        if (!d->prepare(d->current, alpha.current, now, AlphaOverlayTimeline::indefinite)) continue;
        if (alpha.outgoing < 0) {
            if (d->outgoing.cue >= 0) d->outgoing = {};
        } else if (!d->prepare(d->outgoing, alpha.outgoing, now, d->events.at(alpha.current).second)) {
            continue;
        }
        break;
    }
    if (!d->shade) {
        d->shade = new QSGSimpleRectNode();
        d->back = new Plane(QStringLiteral("alpha_media_outgoing"));
        d->front = new Plane(QStringLiteral("alpha_media_current"));
        appendChildNode(d->shade);
        appendChildNode(d->back);
        appendChildNode(d->front);
    }
    const QRectF stage = miacode::preview::scene::stageRectForSize(renderSize);
    d->shade->setRect(stage);
    d->shade->setColor(QColor::fromRgbF(0, 0, 0, alpha.backgroundCover));
    d->back->draw(d->outgoing.frame, alpha.outgoingAlpha, stage, state.render.backgroundScaleMode, textures);
    d->front->draw(d->current.frame, alpha.currentAlpha, stage, state.render.backgroundScaleMode, textures);
    return alpha.backgroundCover > 0;
}
