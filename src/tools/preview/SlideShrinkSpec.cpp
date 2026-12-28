#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewSceneConstants.h"
#include "core/scene/PreviewTrackLayerState.h"
#include "export/video_export/VideoExportSnapshot.h"

#include <QCoreApplication>
#include <QTextStream>

#include <algorithm>
#include <cmath>

namespace {
using namespace miacode::preview::scene;

PreviewFrameState makeFrame(bool wifi = false)
{
    PreviewFrameState frame;
    frame.sceneContentRevision = 1;
    frame.skin.slideTrackImage = QImage(80, 120, QImage::Format_ARGB32_Premultiplied);
    frame.skin.slideTrackImage.fill(Qt::white);
    frame.skin.wifiImages = {frame.skin.slideTrackImage};

    TimelineNoteMarker marker;
    marker.parseOrder = 0;
    marker.type = wifi ? QStringLiteral("wifi") : QStringLiteral("slide");
    marker.lane = 1;
    marker.endLane = 5;
    marker.second = .5;
    marker.slideTraceSecond = 1;
    marker.endSecond = 2;
    marker.slideSegmentShootSeconds = {1};
    marker.slideSegmentDurations = {1};
    if (wifi)
        marker.wifiTrackAreaPoints = {{{10., 0.}, {20., 0.}}, {{30., 0.}, {40., 0.}}};
    else
        marker.slideTrackAreaPoints = {{{{20., 0.}, {10., 0.}}, {{40., 0.}, {30., 0.}}}};
    frame.noteMarkers.append(marker);
    return frame;
}

const QRectF square(0., 0., kLogicalCanvasSize, kLogicalCanvasSize);

PreviewSpriteDescriptors sample(PreviewFrameState& frame, double time)
{
    frame.playheadSeconds = time;
    return buildPreviewTrackLayerState(frame, PreviewActiveMarkerView(frame.noteMarkers), square).sprites;
}

bool close(double a, double b)
{
    return std::abs(a - b) < .0001;
}

miacode::alpha::Event speed(double time, double value)
{
    miacode::alpha::Event event;
    event.second = time;
    event.kind = miacode::alpha::Kind::Sv;
    event.target = miacode::alpha::Target::Slide;
    event.curve.from.x = event.curve.to.x = value;
    return event;
}
}  // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    using namespace miacode::preview::scene;
    int failures = 0;
    const auto check = [&](bool condition, const QString& description) {
        if (!condition) {
            ++failures;
            QTextStream(stderr) << description << Qt::endl;
        }
    };
    auto frame = makeFrame();
    const auto initial = sample(frame, 1.01);
    if (initial.size() != 4) return 1;
    const auto full = initial.first();
    const auto hasScale = [&](const auto& sprites, double x, double scale, bool wifi = false) {
        for (const auto& sprite : sprites) {
            if (!close(sprite.center.x(), kLogicalCanvasCenter + x)) continue;
            return close(sprite.height / full.height, scale)
                && close(sprite.width / full.width, wifi ? scale : 1.)
                && close(sprite.opacity, std::sqrt(scale));
        }
        return false;
    };
    check(!frame.render.slideShrinkAnimation && sample(frame, 1.325).size() == 3
              && sample(frame, 2.075).isEmpty(), "Off by default");

    PreviewPreparedSceneCache cache;
    cache.sync(frame);
    frame.render.slideShrinkAnimation = true;
    check(cache.sync(frame), "Enabling shrink updates the prepared window");
    PreviewLayerWindowCursor cursor;
    for (const double time : {1.325, 1.6, 2.075, 2.16, 1.325, 1.325}) {
        const auto direct = sample(frame, time);
        syncPreviewLayerWindowCursor(cache.slideLikeLayer(), time, &cursor);
        const PreviewActiveMarkerView view(frame.noteMarkers, cache.slideLikeLayer(), cursor);
        const auto prepared = buildPreviewTrackLayerState(frame, view, square).sprites;
        check(direct.size() == prepared.size(), "Seeking and pausing restore visibility");
        if (time == 1.325)
            check(hasScale(prepared, 10, .5) && hasScale(prepared, 20, 1.), "Stock order and local Y scale");
        if (time == 2.075)
            check(prepared.size() == 1 && hasScale(prepared, 40, .5), "Tail remains after the star ends");
        if (time == 2.16) check(prepared.isEmpty(), "Tail expires");
    }

    frame.muriRenderOptions.renderMode = RenderMode::EraseByArea;
    const auto area = sample(frame, 1.575);
    check(hasScale(area, 10, .5) && hasScale(area, 20, .5) && hasScale(area, 30, 1.),
          "Area clear shrinks a group together");
    frame.muriRenderOptions.renderMode = RenderMode::MaimuriDxStyle;
    auto& judgment = frame.muriAnalysisReport.markerStates[makeMarkerAnalysisKey(frame.noteMarkers.first())];
    MuriCheckpointState checkpoint;
    checkpoint.second = 1.4;
    MuriSegmentState segment;
    segment.areaCheckpoints = {{checkpoint}};
    judgment.slideSegments = {segment};
    check(hasScale(sample(frame, 1.475), 10, .5), "Use the actual judge checkpoint");

    auto held = makeFrame();
    held.render.slideShrinkAnimation = true;
    held.noteMarkers.front().fakeTrack = true;
    check(hasScale(sample(held, 1.9), 10, 1.) && hasScale(sample(held, 2.075), 10, .5),
          "FAKE tracks remain whole until their end");

    auto composite = makeFrame();
    composite.render.slideShrinkAnimation = true;
    miacode::alpha::Event size;
    size.kind = miacode::alpha::Kind::Size;
    size.target = miacode::alpha::Target::Slide;
    size.curve.from = size.curve.to = {1.5, .8, 0.};
    auto opacity = size;
    opacity.kind = miacode::alpha::Kind::Alpha;
    opacity.curve.from = opacity.curve.to = {.6, 0., 0.};
    composite.alphaEvents = {size, opacity};
    composite.alphaScene = prepareAlphaScene(composite);
    const auto styled = sample(composite, 1.325);
    check(std::any_of(styled.cbegin(), styled.cend(), [&](const auto& sprite) {
        return close(sprite.center.x(), kLogicalCanvasCenter + 10)
            && close(sprite.width / full.width, 1.5) && close(sprite.height / full.height, .4)
            && close(sprite.opacity, .6 * std::sqrt(.5));
    }), "Shrink multiplies chart SIZE and ALPHA");

    auto fan = makeFrame(true);
    fan.render.slideShrinkAnimation = true;
    check(hasScale(sample(fan, 1.325), 10, .5, true), "Wi-Fi compresses both local axes");
    fan.muriRenderOptions.renderMode = RenderMode::MaimuriDxStyle;
    auto& lanes = fan.muriAnalysisReport.markerStates[makeMarkerAnalysisKey(fan.noteMarkers.first())];
    lanes.wifiLaneProgressSeconds = {{1., 1.4, 1.8}};
    check(hasScale(sample(fan, 1.475), 20, .5, true), "Wi-Fi uses per-lane progress");

    auto generated = makeFrame();
    generated.render.slideShrinkAnimation = true;
    auto& path = generated.noteMarkers.front();
    path.touchSlide = true;
    path.slideJudgeSequences.resize(1);
    path.slideTrackAreaPoints[0] = {{{10., 0.}, {20., 0.}}, {{30., 0.}, {40., 0.}}};
    check(hasScale(sample(generated, 1.175), 10, .5), "Touch Slide uses half-pitch erasure");
    generated.alphaEvents = {speed(0., 1.), speed(1.12, -1.), speed(1.18, 1.)};
    generated.alphaScene = prepareAlphaScene(generated);
    check(hasScale(sample(generated, 1.22), 10, .92) && hasScale(sample(generated, 1.16), 10, 1.)
              && hasScale(sample(generated, 1.22), 10, .92), "Use the latest crossing after an SV reversal");

    for (const auto mode : {VideoExportOutputMode::Mp4, VideoExportOutputMode::Gif}) {
        VideoExportSnapshot snapshot;
        snapshot.outputMode = mode;
        snapshot.difficultyId = 5;
        snapshot.chartTextUtf8 = QStringLiteral("&title=Test\n&first=0\n&lv_5=12\n&inote_5=(120){4}1-5[2:1],E");
        snapshot.outputPath = mode == VideoExportOutputMode::Mp4 ? QStringLiteral("test.mp4") : QStringLiteral("test.gif");
        snapshot.slideShrinkAnimation = true;
        VideoExportSnapshot restored;
        VideoExportTask task;
        check(VideoExportSnapshot::fromJson(snapshot.toJson(), &restored)
                  && buildVideoExportTaskFromSnapshot(restored, &task) && task.slideShrinkAnimation
                  && task.outputMode == mode, "Worker snapshot retains shrink for both video and GIF");
        auto json = snapshot.toJson();
        auto render = json.value("render").toObject();
        render.remove("slide_shrink_animation");
        json.insert("render", render);
        check(VideoExportSnapshot::fromJson(json, &restored) && !restored.slideShrinkAnimation,
              "Old snapshots retain immediate erasure");
    }
    return failures == 0 ? 0 : 1;
}
