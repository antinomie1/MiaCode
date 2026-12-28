#pragma once

#include "core/chart/alpha/AlphaMedia.h"

#include <QHash>

namespace miacode::preview_audio {

// A paused decode mixer is the only input added to the live master. Scheduling
// is in chart samples, so changing its output frequency also scales quiet gaps.
class BassMediaTrack
{
public:
    BassMediaTrack() = default;
    ~BassMediaTrack();
    BassMediaTrack(const BassMediaTrack&) = delete;
    BassMediaTrack& operator=(const BassMediaTrack&) = delete;

    bool setClips(const QVector<alpha::AudioClip>& clips);
    void prepare(quint32 master, const QString& chartPath, double second, double rate, double gain);
    void setGain(double gain);
    void play();
    void pause();
    void stop();

private:
    struct Asset {
        alpha::MediaAsset file;
        QByteArray bytes;
    };
    QHash<QString, Asset> assets_;
    QVector<alpha::AudioClip> clips_;
    QVector<quint32> sources_;
    quint32 mixer_ = 0;
};

}  // namespace miacode::preview_audio
