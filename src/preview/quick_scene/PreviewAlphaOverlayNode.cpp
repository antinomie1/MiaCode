#include "preview/quick_scene/PreviewAlphaOverlayNode.h"

#include "core/chart/alpha/AlphaMedia.h"
#include "core/scene/PreviewFrameState.h"
#include "core/scene/PreviewSceneGeometry.h"
#include "preview/quick_scene/PreviewTextureRepository.h"
#ifdef MIACODE_PREVIEW_FRAME_READER
#include "preview/quick_scene/StageMediaFrameReader.h"
#endif

#include <QImageReader>
#include <QSGOpacityNode>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

using miacode::alpha::Event;
using miacode::preview::scene::PreviewFrameState;
constexpr double noStop = std::numeric_limits<double>::infinity();

double progress(double elapsed, double duration)
{
    return duration > 0 ? std::clamp(elapsed / duration, 0.0, 1.0) : 1.0;
}

struct Envelope {
    double backgroundCover = 0;
    double current = 0;
    double outgoing = 0;
};

struct Cue {
    QString path;
    double start = 0;
    double transition = 0;
    double stop = noStop;
    double release = 0;
    Envelope atStart;

    // Like View's MediaTimelineController, the original PV fades to black
    // independently of the two sprites' replacement crossfade. Evaluate at
    // an absolute time so paused seeks never accumulate opacity.
    Envelope sample(double now, double eof = noStop) const
    {
        const double end = std::min(stop, eof);
        const double fade = stop <= eof ? release : transition;
        const double blend = progress(std::min(now, end) - start, transition);
        const double alpha = (atStart.backgroundCover + (1 - atStart.backgroundCover) * blend)
            * (now >= end ? 1 - progress(now - end, fade) : 1);
        if (alpha <= 0) return {};
        if (atStart.current <= 0) return {alpha, alpha, 0};
        const double replacement = progress(now - start, transition);
        return {alpha, alpha * replacement, atStart.current * (1 - replacement)};
    }
};

double transitionSeconds(const Event& event)
{
    const bool on = event.arguments.front().compare(u"True", Qt::CaseInsensitive) == 0;
    if (event.arguments.size() <= (on ? 2 : 1)) return 0;
    const QString& value = event.arguments.back();
    const int colon = value.indexOf(u':');
    if (colon < 0) return value.toDouble();
    return 240.0 / event.bpm / value.left(colon).toDouble() * value.mid(colon + 1).toDouble();
}

QVector<Cue> makeCues(const QVector<Event>& events, const QString& directory)
{
    QVector<Cue> cues;
    for (const Event& event : events) {
        if (event.kind != miacode::alpha::Kind::Media || event.name != u"PVOVERLAY"
            || event.arguments.isEmpty()) continue;
        const double transition = transitionSeconds(event);
        if (event.arguments.front().compare(u"False", Qt::CaseInsensitive) == 0) {
            if (!cues.isEmpty() && cues.back().stop == noStop) {
                cues.back().stop = event.second;
                cues.back().release = transition;
            }
            continue;
        }
        Cue cue;
        cue.path = miacode::alpha::mediaFile(directory, event.arguments.value(1));
        if (cue.path.isEmpty()) continue;
        cue.start = event.second;
        cue.transition = transition;
        if (!cues.isEmpty() && transition > 0) cue.atStart = cues.back().sample(event.second);
        cues.append(cue);
    }
    return cues;
}

// Readers follow cue identity, not filename: consecutive True commands can
// restart the very same MP4 while its previous instance is fading out.
struct Source {
    int cue = -1;
    QImage frame;
    double eof = noStop;
#ifdef MIACODE_PREVIEW_FRAME_READER
    std::unique_ptr<StageMediaFrameReader> movie;
#endif

    void load(const Cue& item, int index, const QSize& size)
    {
        *this = Source();
        cue = index;
        if (!item.path.endsWith(u".mp4", Qt::CaseInsensitive)) {
            QImageReader image(item.path);
            image.setAutoTransform(true);
            frame = image.read();
            return;
        }
#ifdef MIACODE_PREVIEW_FRAME_READER
        QString error;
        movie = std::make_unique<StageMediaFrameReader>();
        if (!movie->open(item.path, size, &error, true)) {
            movie.reset();
            return;
        }
        if (movie->durationSeconds() > 0) eof = item.start + movie->durationSeconds();
#else
        Q_UNUSED(size);
#endif
    }

    void sample(const Cue& item, double now)
    {
#ifdef MIACODE_PREVIEW_FRAME_READER
        if (!movie) return;
        QString error;
        const double elapsed = std::max(0.0, std::min(now, eof - 0.000001) - item.start);
        frame = movie->frameAt(elapsed, &error);
        if (movie->durationSeconds() > 0) eof = item.start + movie->durationSeconds();
#else
        Q_UNUSED(item);
        Q_UNUSED(now);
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
    QVector<Cue> cues;
    QString directory;
    QSize size;
    Source current;
    Source outgoing;
    QSGSimpleRectNode* shade = nullptr;
    Plane* front = nullptr;
    Plane* back = nullptr;

    void hide(PreviewTextureRepository* textures)
    {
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
    if (d->events.constData() != state.alphaEvents.constData() || d->directory != state.chartDirectory) {
        d->events = state.alphaEvents;
        d->directory = state.chartDirectory;
        d->cues = makeCues(d->events, d->directory);
        d->current = {};
        d->outgoing = {};
        d->hide(textures);
    }
    if (d->cues.isEmpty()) return false;
    if (d->size != renderSize) {
        d->size = renderSize;
        d->current = {};
        d->outgoing = {};
    }
    const double now = state.playheadSeconds;
    const auto next = std::upper_bound(d->cues.cbegin(), d->cues.cend(), now,
        [](double time, const Cue& cue) { return time < cue.start; });
    if (next == d->cues.cbegin()) {
        d->hide(textures);
        return false;
    }
    const int index = int(next - d->cues.cbegin()) - 1;
    Cue cue = d->cues.at(index);
    if (now >= cue.stop + cue.release) {
        d->hide(textures);
        return false;
    }
    if (d->current.cue != index) {
        if (d->outgoing.cue == index || d->current.cue == index - 1)
            std::swap(d->current, d->outgoing);
        if (d->current.cue != index) d->current.load(cue, index, renderSize);
    }
    if (now >= d->current.eof + cue.transition) {
        d->hide(textures);
        return false;
    }
    d->current.sample(cue, now);
    if (d->current.frame.isNull()) {
        d->hide(textures);
        return false;
    }
    if (index > 0 && cue.atStart.current > 0 && now < cue.start + cue.transition) {
        const Cue& previous = d->cues.at(index - 1);
        if (d->outgoing.cue != index - 1) d->outgoing.load(previous, index - 1, renderSize);
        cue.atStart = previous.sample(cue.start, d->outgoing.eof);
        if (cue.atStart.current > 0) d->outgoing.sample(previous, now);
    } else if (d->outgoing.cue >= 0) {
        d->outgoing = {};
    }
    const Envelope alpha = cue.sample(now, d->current.eof);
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
    d->back->draw(d->outgoing.frame, alpha.outgoing, stage, state.render.backgroundScaleMode, textures);
    d->front->draw(d->current.frame, alpha.current, stage, state.render.backgroundScaleMode, textures);
    return alpha.backgroundCover > 0;
}
