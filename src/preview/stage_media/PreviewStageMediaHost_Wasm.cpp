// SPDX-License-Identifier: GPL-3.0-only
// Browser backend for the unchanged Qt Quick PreviewStageMediaHost interface.
#include "preview/stage_media/PreviewStageMediaHost.h"
#include "core/chart/ChartAssetPaths.h"
#include <QMediaPlayer>
#include <QVideoSink>
#include <QFileInfo>
#include <QAudioOutput>
#include <QTimer>
#include <QVariant>
#include <QtMath>

PreviewStageMediaHost::PreviewStageMediaHost(QObject* parent) : QObject(parent) {}
PreviewStageMediaHost::~PreviewStageMediaHost() = default;

void PreviewStageMediaHost::initializeBackendObjects()
{
    if (player_ || shuttingDown_) return;
    player_ = new QMediaPlayer(this);
    browserDecodeSink_ = new QVideoSink(this);
    player_->setVideoSink(browserDecodeSink_);
    // The attached video is a muted background. Native song audio owns the clock.
    browserVideoAudio_ = new QAudioOutput(this);
    player_->setAudioOutput(browserVideoAudio_);
    browserVideoAudio_->setMuted(true);
    connect(browserDecodeSink_, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame& f) {
        if (mediaKind_ != MediaKind::Video || !f.isValid()) return;
        lastVideoFrame_ = f;
        if (videoFrameElapsed_.isValid()) videoFrameElapsed_.restart(); else videoFrameElapsed_.start();
        videoFpsMonitor_.record(videoFpsMonitor_.steadyNowNs());
        ++videoFrameCountTotal_;
        refreshVideoOutputFrames();
        // Browser decoding/seek is asynchronous. A delivered frame near the
        // requested media time satisfies the original transport handshake.
        const double actual = currentPlaybackSecond();
        if (preparedPlaybackPending_ && qAbs(actual-preparedPlaybackTargetSecond_) < 0.12) {
            preparedPlaybackPending_=false; preparedPlaybackReady_=true;
            emit playbackStartPrepared(preparedPlaybackTargetSecond_, preparedPlaybackTransaction_);
        }
        if (pausedSeekCompletionPending_ && qAbs(actual-pausedSeekTargetSecond_) < 0.12) {
            pausedSeekCompletionPending_=false;
            emit pausedSeekCompleted(pausedSeekTargetSecond_, pausedSeekGeneration_);
        }
        updateClockDelta();
        emit diagnosticsChanged();
    });
    connect(player_, &QMediaPlayer::positionChanged, this, [this](qint64) {
        updateClockDelta();
        emit playbackPositionChanged(currentPlaybackSecond());
        emit diagnosticsChanged();
    });
    connect(player_, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState state) {
        videoPlaybackActive_ = state == QMediaPlayer::PlayingState;
        if (videoPlaybackActive_ && browserVideoAudio_) {
            // Qt's WASM plugin ignores mute/rate updates until Started.
            browserVideoAudio_->setMuted(false);
            browserVideoAudio_->setMuted(true);
            player_->setPlaybackRate(playbackRate_);
        }
        emit diagnosticsChanged();
    });
    connect(player_, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus state) {
        if (state == QMediaPlayer::LoadedMedia && mediaKind_ == MediaKind::Video) {
            setPlayheadSeconds(lastTimelineSecond_);
            if (transportPlaying_) startPlayback(lastTimelineSecond_);
        }
    });
    connect(player_, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString& msg) {
        qWarning("Browser PV decode: %s", qPrintable(msg));
        if (mediaKind_ != MediaKind::Video) return;
        const QString image = miacode::chart_assets::resolveUsableBackgroundImagePath(chartPath_);
        clearMedia();
        if (!image.isEmpty()) loadImageMedia(image);
    });
}

void PreviewStageMediaHost::attachVideoOutputObject(QObject* o) { attachVideoOutputObjects(o,nullptr); }
void PreviewStageMediaHost::attachVideoOutputObjects(QObject* o, QObject* i) {
    videoOutputObject_ = o; innerVideoOutputObject_ = i; bindVideoOutput();
}
void PreviewStageMediaHost::detachVideoOutputObject(QObject* o) { detachVideoOutputObjects(o,nullptr); }
void PreviewStageMediaHost::detachVideoOutputObjects(QObject* o, QObject* i) {
    clearVideoOutputSink(o); clearVideoOutputSink(i);
    if (videoOutputObject_ == o) videoOutputObject_.clear();
    if (innerVideoOutputObject_ == i) innerVideoOutputObject_.clear();
    bindVideoOutput();
}
QVideoSink* PreviewStageMediaHost::resolveVideoSink(QObject* o) {
    return o ? qobject_cast<QVideoSink*>(o->property("videoSink").value<QObject*>()) : nullptr;
}
void PreviewStageMediaHost::clearVideoOutputSink(QObject* o) {
    if (auto* s = resolveVideoSink(o)) s->setVideoFrame(QVideoFrame());
}
void PreviewStageMediaHost::pushVideoFrameToSink(QVideoSink* s, const QVideoFrame& f, bool forceRepush) {
    if (!s) return;
    if (forceRepush) s->setVideoFrame(QVideoFrame());
    s->setVideoFrame(f);
}
void PreviewStageMediaHost::refreshVideoOutputFrames() {
    if (!lastVideoFrame_.isValid()) return;
    pushVideoFrameToSink(videoSink_, lastVideoFrame_);
    if (innerVideoSinkActive()) pushVideoFrameToSink(innerVideoSink_, lastVideoFrame_);
}
void PreviewStageMediaHost::bindVideoOutput() {
    videoSink_ = resolveVideoSink(videoOutputObject_); innerVideoSink_ = resolveVideoSink(innerVideoOutputObject_);
    refreshVideoOutputFrames();
}
bool PreviewStageMediaHost::innerVideoSinkActive() const {
    return innerVideoSink_ && innerVideoSink_ != videoSink_ && backgroundScaleMode_ == PreviewBackgroundScaleMode::InnerCircleFitOuterFill;
}
bool PreviewStageMediaHost::hasResolvedMedia() const { return mediaKind_ != MediaKind::None; }
bool PreviewStageMediaHost::hasVideoMedia() const { return mediaKind_ == MediaKind::Video; }
bool PreviewStageMediaHost::chartHasVideoBackground() const {
    const auto p = miacode::chart_assets::resolveChartVideoPath(chartPath_, chartVideoOverridePath_);
    return !p.isEmpty() || miacode::chart_assets::isVideoBackgroundPath(resolveMediaPath(chartPath_));
}
bool PreviewStageMediaHost::hidePv() const { return hidePv_; }
void PreviewStageMediaHost::setHidePv(bool v) {
    if (hidePv_ == v) return;
    hidePv_ = v; emit hidePvChanged(); reloadCurrentMediaPreservingPlayback();
}
void PreviewStageMediaHost::setMissingMediaFallbackEnabled(bool v) {
    if (missingMediaFallbackEnabled_ == v) return;
    missingMediaFallbackEnabled_ = v; reloadCurrentMediaPreservingPlayback();
}
bool PreviewStageMediaHost::mediaVisible() const { return mediaVisible_; }
void PreviewStageMediaHost::setMediaVisible(bool v) {
    if (mediaVisible_ == v) return;
    mediaVisible_ = v; emit mediaVisibilityChanged();
}
QUrl PreviewStageMediaHost::imageSource() const { return imageSource_; }
QString PreviewStageMediaHost::resolvedVideoPath() const { return hasVideoMedia() ? mediaPath_ : QString(); }
int PreviewStageMediaHost::backgroundScaleMode() const { return static_cast<int>(backgroundScaleMode_); }
void PreviewStageMediaHost::setBackgroundScaleModeValue(int mode) {
    if (mode < 0 || mode > static_cast<int>(PreviewBackgroundScaleMode::InnerCircleFitOuterFill))
        mode = static_cast<int>(PreviewBackgroundScaleMode::FillCrop);
    setBackgroundScaleMode(static_cast<PreviewBackgroundScaleMode>(mode));
}
void PreviewStageMediaHost::setBackgroundScaleMode(PreviewBackgroundScaleMode mode) {
    if (backgroundScaleMode_ == mode) return;
    backgroundScaleMode_ = mode;
    if (innerVideoSink_ && !innerVideoSinkActive()) innerVideoSink_->setVideoFrame(QVideoFrame());
    refreshVideoOutputFrames(); emit backgroundScaleModeChanged();
}
double PreviewStageMediaHost::layoutSquareScale() const { return layoutSquareScale_; }
void PreviewStageMediaHost::setLayoutSquareScale(double scale) {
    if (qFuzzyCompare(layoutSquareScale_, scale)) return;
    layoutSquareScale_ = scale; emit layoutSquareScaleChanged();
}
QString PreviewStageMediaHost::resolveMediaPath(const QString& path) const {
    return miacode::chart_assets::resolveBackgroundMediaPath(path);
}
QString PreviewStageMediaHost::resolveStageMediaPath(const QString& path,const QString& overridePath) const {
    QString resolved = miacode::chart_assets::resolveChartVideoPath(path, overridePath);
    if (resolved.isEmpty()) resolved = resolveMediaPath(path);
    if (!hidePv_ && miacode::chart_assets::isVideoBackgroundPath(resolved)) return resolved;
    const QString image = miacode::chart_assets::resolveUsableBackgroundImagePath(path);
    if (!image.isEmpty() || !missingMediaFallbackEnabled_) return image;
    return miacode::chart_assets::resolveDisplayBackgroundImagePath(path);
}
void PreviewStageMediaHost::setChartPath(const QString& path,const QString& overridePath) {
    chartPath_ = path; chartVideoOverridePath_ = overridePath;
    reloadCurrentMediaPreservingPlayback();
}
void PreviewStageMediaHost::reloadCurrentMediaPreservingPlayback() {
    const bool playing = transportPlaying_; const double pos = lastTimelineSecond_;
    const QString path = resolveStageMediaPath(chartPath_, chartVideoOverridePath_);
    if (path == mediaPath_) return;
    clearMedia();
    if (path.isEmpty()) return;
    mediaPath_ = path;
    if (miacode::chart_assets::isVideoBackgroundPath(path)) loadVideoMedia(path); else loadImageMedia(path);
    setPlayheadSeconds(pos);
    if (playing) startPlayback(pos);
}
void PreviewStageMediaHost::clearMedia() {
    mediaKind_ = MediaKind::None; mediaPath_.clear(); imageSource_ = QUrl();
    cancelPreparedPlaybackStart(); pausedSeekCompletionPending_=false; ++pausedSeekTimeoutSerial_;
    transportPlaying_ = false; videoPlaybackActive_ = false; lastVideoFrame_ = QVideoFrame();
    if (player_) { player_->stop(); player_->setSource(QUrl()); }

    clearVideoOutputSink(videoOutputObject_); clearVideoOutputSink(innerVideoOutputObject_);
    videoFrameElapsed_.invalidate(); videoFrameCountTotal_ = 0; videoFpsMonitor_.reset();
    emit mediaStateChanged(); emit imageSourceChanged(); emit diagnosticsChanged();
}
void PreviewStageMediaHost::loadImageMedia(const QString& p) {
    mediaKind_ = MediaKind::Image; mediaPath_ = p;
    imageSource_ = miacode::chart_assets::displayBackgroundImageUrl(p);
    emit imageSourceChanged(); emit mediaStateChanged();
}
void PreviewStageMediaHost::loadVideoMedia(const QString& p) {
    initializeBackendObjects();
    if (!player_) return;
    // Qt's official WASM video output reads local URLs from MEMFS and
    // creates a browser Blob URL internally.
    if (!QFileInfo::exists(p)) return;
    mediaKind_ = MediaKind::Video; mediaPath_ = p;
    player_->setSource(QUrl::fromLocalFile(p));
    player_->setPlaybackRate(playbackRate_);
    emit mediaStateChanged(); emit diagnosticsChanged();
}
bool PreviewStageMediaHost::releaseDecoderForFileReplace() {
    clearMedia();
    if (player_) { delete player_; player_=nullptr; }
    if (browserDecodeSink_) { delete browserDecodeSink_; browserDecodeSink_=nullptr; }
    if (browserVideoAudio_) { delete browserVideoAudio_; browserVideoAudio_=nullptr; }
    return true;
}
void PreviewStageMediaHost::shutdownForAppExit() { shuttingDown_ = true; releaseDecoderForFileReplace(); }
void PreviewStageMediaHost::setPlaybackRate(double r) {
    playbackRate_=r; if (player_) player_->setPlaybackRate(r);
}
void PreviewStageMediaHost::setTimelineOffsetSeconds(double s) { timelineOffsetSeconds_=s; }
void PreviewStageMediaHost::setPlaybackTransactionId(quint64 id) { playbackTransactionId_=id; }
void PreviewStageMediaHost::preparePlaybackStart(double seconds, quint64 id) {
    pausePlayback(); setPlayheadSeconds(seconds);
    preparedPlaybackTransaction_=id; preparedPlaybackTargetSecond_=seconds;
    preparedPlaybackReady_=false; preparedPlaybackPending_=true;
    const auto serial=++preparedPlaybackTimeoutSerial_;
    QTimer::singleShot(hasVideoMedia()?700:0, this,[this,seconds,id,serial] {
        if (preparedPlaybackPending_ && preparedPlaybackTransaction_==id && serial==preparedPlaybackTimeoutSerial_) {
            // A browser codec waiting for a user gesture must not block chart playback.
            preparedPlaybackPending_=false; preparedPlaybackReady_=true;
            emit playbackStartPrepared(seconds,id);
        }
    });
}
void PreviewStageMediaHost::commitPreparedPlaybackStart(double s) {
    cancelPreparedPlaybackStart(); startPlayback(s);
}
void PreviewStageMediaHost::cancelPreparedPlaybackStart(quint64 id) {
    if (!id || id == preparedPlaybackTransaction_) { preparedPlaybackReady_=false; preparedPlaybackPending_=false; preparedPlaybackTransaction_=0; ++preparedPlaybackTimeoutSerial_; }
}
bool PreviewStageMediaHost::hasPreparedPlaybackStart(quint64 id) const { return (preparedPlaybackReady_ || preparedPlaybackPending_) && id == preparedPlaybackTransaction_; }
void PreviewStageMediaHost::setPlayheadSeconds(double s) {
    lastTimelineSecond_=s;
    if (hasVideoMedia() && player_) player_->setPosition(qMax<qint64>(0,qRound64((s+timelineOffsetSeconds_)*1000)));
}
void PreviewStageMediaHost::submitPausedSeek(double s, quint64 gen) {
    setPlayheadSeconds(s); pausedSeekGeneration_=gen; pausedSeekTargetSecond_=s;
    pausedSeekCompletionPending_=true;
    const auto serial=++pausedSeekTimeoutSerial_;
    QTimer::singleShot(hasVideoMedia()?700:0,this,[this,s,gen,serial]{
        if (pausedSeekCompletionPending_ && pausedSeekGeneration_==gen && serial==pausedSeekTimeoutSerial_) {
            pausedSeekCompletionPending_=false;
            emit pausedSeekCompleted(s,gen);
        }
    });
}
void PreviewStageMediaHost::startPlayback(double s) {
    setPlayheadSeconds(s); transportPlaying_=true;
    if (hasVideoMedia() && player_ && s+timelineOffsetSeconds_>=0) player_->play();
}
void PreviewStageMediaHost::syncPlayback(double s) {
    lastTimelineSecond_=s;
    if (!hasVideoMedia() || !player_) return;
    const double target=s+timelineOffsetSeconds_;
    if (target<0) { player_->pause(); return; }
    if (qAbs(player_->position()/1000.0-target)>0.25) player_->setPosition(qRound64(target*1000));
    if (transportPlaying_ && player_->playbackState()!=QMediaPlayer::PlayingState
        && player_->mediaStatus()!=QMediaPlayer::EndOfMedia) player_->play();
}
void PreviewStageMediaHost::pausePlayback() { transportPlaying_=false; if (player_) player_->pause(); }
double PreviewStageMediaHost::currentPlaybackSecond() const {
    return hasVideoMedia() && player_ ? player_->position()/1000.0-timelineOffsetSeconds_ : lastTimelineSecond_;
}
bool PreviewStageMediaHost::videoPlaybackActive() const { return videoPlaybackActive_; }
bool PreviewStageMediaHost::hasVideoFrame() const { return lastVideoFrame_.isValid(); }
double PreviewStageMediaHost::clockDeltaSeconds() const { return clockDeltaSeconds_; }
void PreviewStageMediaHost::updateClockDelta() { clockDeltaSeconds_=currentPlaybackSecond()-observedPlayheadSecond_; }
qint64 PreviewStageMediaHost::videoFrameAgeMs() const { return videoFrameElapsed_.isValid()?videoFrameElapsed_.elapsed():-1; }
qint64 PreviewStageMediaHost::videoFrameCountTotal() const { return videoFrameCountTotal_; }
double PreviewStageMediaHost::videoFrameRateEstimate() const { return videoFpsMonitor_.snapshot(videoFpsMonitor_.steadyNowNs()).fps; }
double PreviewStageMediaHost::videoFrameIntervalAvgMs() const { return videoFpsMonitor_.snapshot(videoFpsMonitor_.steadyNowNs()).avgFrameMs; }
double PreviewStageMediaHost::videoFrameIntervalMaxMs() const { return videoFpsMonitor_.snapshot(videoFpsMonitor_.steadyNowNs()).maxFrameMs; }
qint64 PreviewStageMediaHost::videoFrameStallCount() const { return 0; }
bool PreviewStageMediaHost::videoFrameStalled() const { return false; }
void PreviewStageMediaHost::noteFirstPlaybackRenderStall(quint64, qint64, double, double) {}
void PreviewStageMediaHost::reportImageLoadFailure(const QUrl& source) { if (source==imageSource_) clearMedia(); }
void PreviewStageMediaHost::setObservedPlayheadSecond(double s) { observedPlayheadSecond_=s; updateClockDelta(); }
QString PreviewStageMediaHost::debugMediaTypeName() const {
    return mediaKind_==MediaKind::Video?QStringLiteral("video"):mediaKind_==MediaKind::Image?QStringLiteral("image"):QStringLiteral("none");
}
void PreviewStageMediaHost::setVideoDecodePreference(bool p) { videoDecodePreferSoftware_=p; }
bool PreviewStageMediaHost::videoDecodeUsesSoftware() const { return false; }
QString PreviewStageMediaHost::videoDecodeDescription() const { return QStringLiteral("Browser media decoder"); }
