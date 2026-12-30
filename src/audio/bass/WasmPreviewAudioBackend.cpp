// SPDX-License-Identifier: GPL-3.0-only
// Browser implementation of the existing playback boundary. No desktop UI changes.
#include "audio/PreviewAudioWorkerFactory.h"
#include "core/chart/ChartAssetPaths.h"
#include "core/scene/PreviewSfxAssets.h"
#include <QAudioOutput>
#include <QBuffer>
#include <QElapsedTimer>
#include <QFile>
#include <QMediaPlayer>
#include <QSoundEffect>
#include <cmath>
#include <limits>

namespace miacode::preview_audio {
namespace {
class BrowserAudio final : public PreviewAudioBackend {
public:
    BrowserAudio() { player.setAudioOutput(&output); alphaPlayer.setAudioOutput(&alphaOutput); }
    QString backendId() const override {return QStringLiteral("wasm-qtmedia");}
    bool canBePrimary(QString* reason) const override {if(reason) reason->clear(); return true;}
    bool audioEngineInitialized() const override {return true;}
    void setWarmupResolvedPaths(const QString& chart,const QString& track,const QString& effects) override {
        sfxDir=effects; chartPath=chart; loadTrack(track);
    }
    void reloadAssets(const PreviewAudioSettings& s) override {applyLevels(s); sfxDir=preview_sfx::resolveSfxDirectory();}
    void setChartPath(const QString& chart) override {
        chartPath=chart; sfxDir=preview_sfx::resolveSfxDirectory(); loadTrack(chart_assets::resolveTrackPath(chart));
    }
    void setBackgroundTrackOffsetSeconds(double s) override {offset=std::isfinite(s)?s:0;}
    void setBackgroundTrackPlaybackRate(double r) override {setRate(r);}
    void applyPlaybackRateAtChartSecond(double r,double s) override {setRate(r); seekRetainedPreviewPlaybackTransaction(s,running);}
    void applyLevels(const PreviewAudioSettings& s) override {settings=s;output.setVolume(float(previewTrackVolume(s)));alphaOutput.setVolume(float(previewTrackVolume(s)));}
    void setAdditionalAudio(const QVector<alpha::AudioClip>& clips) override {
        if(clips!=alphaClips){resetAlpha();alphaClips=clips;}
    }
    void configureTimeline(const QVector<TimelineNoteMarker>& markers,double r,const PreviewTimingSettings& timing) override {
        QVector<preview_sfx_timeline::Event> raw;
        
        preview_sfx_timeline::buildTimeline(markers,r,timing,&raw,&touchSpans,settings.mineSfxEnabled);
        events=preview_sfx_timeline::buildScheduledPlaybacks(raw,settings.breakSlideTailCheerMuted);
        resetCursor(authoritativePlaybackSecond(),true);
    }
    void clearTimeline() override {events.clear();touchSpans.clear();cursor=0;stopTouchhold();}
    void setPlaybackTransactionId(quint64) override {}
    double preparePreviewPlaybackTransaction(double s,bool,double r) override {stopSfxVoices();pauseBackgroundTrack();resetAlpha();running=false;anchor=s;setRate(r);resetCursor(s,true);prepared=true;return s;}
    void commitPreparedPreviewPlayback() override {if(!prepared)return;prepared=false;running=true;mode=RetainedPlaybackMode::None;elapsed.restart();startBackgroundTrack(anchor);syncAlpha(anchor);syncTouchhold(anchor);}
    void cancelPreparedPreviewPlayback() override {prepared=false;running=false;pauseBackgroundTrack();}
    double preparedStartSecond() const override {return anchor;}
    void applyPausedPreviewState(const QVector<TimelineNoteMarker>& markers,bool changed,double s,double r,const PreviewTimingSettings& t) override {setRate(r);if(changed)configureTimeline(markers,r,t);resetRetainedPreviewPlaybackTransaction(s);}
    double startPreviewPlaybackTransaction(double s,bool resume,double r) override {preparePreviewPlaybackTransaction(s,resume,r);commitPreparedPreviewPlayback();return s;}
    PausePreviewResult capturePausedPreviewTransaction() override {return pausePreviewPlaybackTransaction();}
    PausePreviewResult pausePreviewPlaybackTransaction() override {const auto s=authoritativePlaybackSecond();const bool used=isBackgroundTrackRunning();running=false;anchor=s;pauseBackgroundTrack();alphaPlayer.pause();stopTouchhold();mode=RetainedPlaybackMode::PausedAnchored;return {used,s,mode,retainedBgmState()};}
    double resumeRetainedPreviewPlaybackTransaction() override {return startPreviewPlaybackTransaction(anchor,true,rate);}
    double seekRetainedPreviewPlaybackTransaction(double s,bool play) override {preparePreviewPlaybackTransaction(s,false,rate);if(play)commitPreparedPreviewPlayback();else{prepared=false;mode=RetainedPlaybackMode::PausedAnchored;}return s;}
    void resetRetainedPreviewPlaybackTransaction(double s) override {seekRetainedPreviewPlaybackTransaction(s,false);}
    void clearRetainedPreviewPlaybackTransaction() override {stopAll();mode=RetainedPlaybackMode::None;}
    RetainedPlaybackMode retainedPlaybackMode() const override {return mode;}
    RetainedBgmState retainedBgmState() const override {return hasBackgroundTrack()?RetainedBgmState::LoadedUsable:RetainedBgmState::NoneLoaded;}
    double authoritativePlaybackSecond() const override {
        const double audio=backgroundPlaybackSecond();
        return running?(std::isfinite(audio)?audio:anchor+elapsed.elapsed()/1000.0*rate):anchor;
    }
    double syncPreviewPlaybackClockTransaction(double fallback) override {
        if(!running)return fallback; const double t=authoritativePlaybackSecond();syncBackgroundTrack(t);syncAlpha(t);syncTouchhold(t);drainEvents(t);return t;
    }
    void resetCursor(double s,bool include) override {cursor=0;while(cursor<events.size()&&(include?events[cursor].second<s:events[cursor].second<=s))++cursor;}
    void drainEvents(double s) override {while(cursor<events.size()&&events[cursor].second<=s){const auto& e=events[cursor++];if(e.second>=s-0.15)audition(e.kind,e.gain);}}
    void pauseTouchholdVoices() override {stopTouchhold();}
    void restoreTouchholdVoices(double s) override {syncTouchhold(s);}
    void syncBackgroundTrack(double s) override {if(running&&hasBackgroundTrack()&&s+offset>=0&&!trackStarted)startBackgroundTrack(s);}
    bool hasBackgroundTrack() const override {return mediaBytes.isOpen()&&player.mediaStatus()!=QMediaPlayer::InvalidMedia;}
    bool isBackgroundTrackRunning() const override {return player.playbackState()==QMediaPlayer::PlayingState;}
    void startBackgroundTrack(double s) override {if(!hasBackgroundTrack()||s+offset<0)return;trackStarted=true;player.setPosition(qRound64((s+offset)*1000.));player.play();}
    void seekBackgroundTrack(double s) override {if(hasBackgroundTrack())player.setPosition(qMax<qint64>(0,qRound64((s+offset)*1000.)));}
    void pauseBackgroundTrack() override {player.pause();trackStarted=false;}
    double backgroundPlaybackSecond() const override {
        if(!isBackgroundTrackRunning()||player.mediaStatus()==QMediaPlayer::StalledMedia||player.mediaStatus()==QMediaPlayer::LoadingMedia||player.mediaStatus()==QMediaPlayer::EndOfMedia)return std::numeric_limits<double>::quiet_NaN();
        return player.position()/1000.0-offset;
    }
    bool audition(const QString& kind,double gain) override {
        const QString file=preview_sfx::assetFilePathForKind(sfxDir,kind);
        if(!QFileInfo(file).isFile())return false;
        auto& voice=voices[kind];
        if(!voice){voice=std::make_shared<QSoundEffect>();voice->setSource(QUrl::fromLocalFile(file));}
        voice->setVolume(float(qBound(0.,previewSfxVolumeForKind(settings,kind)*gain,1.)));voice->play();return true;
    }
    void stopSfxVoices() override {for(auto& v:voices)v->stop();stopTouchhold();}
    void stopAll() override {running=false;prepared=false;trackStarted=false;player.stop();resetAlpha();stopSfxVoices();}
private:
    void setRate(double r){rate=std::isfinite(r)?qBound(.25,r,4.):1.;player.setPlaybackRate(rate);alphaPlayer.setPlaybackRate(rate);}
    void loadTrack(const QString& path){
        stopAll();player.setSource(QUrl());mediaBytes.close();mediaBytes.setData(QByteArray());
        QFile f(path);if(!f.open(QIODevice::ReadOnly))return;
        mediaBytes.setData(f.readAll());mediaBytes.open(QIODevice::ReadOnly);
        player.setSourceDevice(&mediaBytes); // Qt WASM routes nonempty URL to network instead of the QIODevice.
    }
    void resetAlpha(){
        alphaPlayer.stop();alphaPlayer.setSource(QUrl());alphaBytes.close();alphaBytes.setData(QByteArray());alphaIndex=-1;
    }
    void syncAlpha(double s){
        int index=-1;for(int i=0;i<alphaClips.size();++i)if(s>=alphaClips[i].start&&s<alphaClips[i].end){index=i;break;}
        if(index==alphaIndex)return;
        resetAlpha();alphaIndex=index;
        if(index<0)return;
        const auto& clip=alphaClips[index];
        QFile file(alpha::mediaFile(QFileInfo(chartPath).absolutePath(),clip.path));
        if(!file.open(QIODevice::ReadOnly))return;
        alphaBytes.setData(file.readAll());alphaBytes.open(QIODevice::ReadOnly);
        alphaPlayer.setSourceDevice(&alphaBytes);
        alphaPlayer.setPosition(qRound64((s-clip.start)*1000.));alphaPlayer.play();
    }
    void stopTouchhold(){if(touchhold)touchhold->stop();touchholdActive=false;}
    void syncTouchhold(double second){
        bool active=false;for(const auto& span:touchSpans)if(second>=span.startSecond&&second<span.endSecond){active=true;break;}
        if(active==touchholdActive)return;
        if(!active){stopTouchhold();return;}
        const QString file=preview_sfx::assetFilePathForKind(sfxDir,QStringLiteral("touchhold"));
        if(!QFileInfo(file).isFile())return;
        if(!touchhold){touchhold=std::make_shared<QSoundEffect>();touchhold->setSource(QUrl::fromLocalFile(file));touchhold->setLoopCount(QSoundEffect::Infinite);}
        touchhold->setVolume(float(previewSfxVolumeForKind(settings,QStringLiteral("touchhold"))));touchhold->play();touchholdActive=true;
    }
    QBuffer alphaBytes;QAudioOutput alphaOutput;QMediaPlayer alphaPlayer;QVector<alpha::AudioClip> alphaClips;int alphaIndex=-1;
    QVector<preview_sfx_timeline::TouchholdSpan> touchSpans;std::shared_ptr<QSoundEffect> touchhold;bool touchholdActive=false;
    QBuffer mediaBytes; QAudioOutput output; QMediaPlayer player; QElapsedTimer elapsed;
    PreviewAudioSettings settings; QString chartPath,sfxDir;
    QVector<preview_sfx_timeline::ScheduledPlayback> events; qsizetype cursor=0;
    QHash<QString,std::shared_ptr<QSoundEffect>> voices;
    double anchor=0,offset=0,rate=1;bool running=false,prepared=false,trackStarted=false;
    RetainedPlaybackMode mode=RetainedPlaybackMode::None;
};
}
PreviewAudioBackendProvider bassPreviewAudioBackendProvider() {
    return {[]{return std::make_unique<BrowserAudio>();},{},[]{return QVector<PreviewAudioOutputDeviceInfo>{{{},QStringLiteral("Browser default"),QStringLiteral("WebAudio"),true,true}};}};
}
}
