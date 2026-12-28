#include "audio/bass/BassMediaTrack.h"

#include "audio/PreviewAudioMixConfig.h"
#include "common/DebugLog.h"

#include "bass.h"
#include "bassmix.h"

#include <QFile>
#include <QtMath>
#include <utility>

namespace miacode::preview_audio {

BassMediaTrack::~BassMediaTrack()
{
    stop();
}

bool BassMediaTrack::setClips(const QVector<alpha::AudioClip>& clips)
{
    if (clips == clips_) return false;
    stop();
    clips_ = clips;
    return true;
}

void BassMediaTrack::prepare(quint32 master, const QString& chartPath,
                             double second, double rate, double gain)
{
    if (clips_.isEmpty() || !master || chartPath.isEmpty()) return;
    const QString directory = QFileInfo(chartPath).absolutePath();
    // Retain the exact cursor and all delayed starts on resume, unless a
    // file was replaced, removed or supplied while the chart was paused.
    if (mixer_) {
        for (auto it = assets_.cbegin(); it != assets_.cend(); ++it) {
            if (it->file != alpha::mediaAsset(directory, it.key())) {
                stop();
                break;
            }
        }
        if (mixer_) return;
    }
    mixer_ = BASS_Mixer_StreamCreate(kMixSampleRate, kMixChannels,
        BASS_STREAM_DECODE | BASS_SAMPLE_FLOAT | BASS_MIXER_NONSTOP | BASS_MIXER_NOSPEAKER);
    if (!mixer_) return;

    for (const auto& clip : std::as_const(clips_)) {
        const double start = qMax(clip.start, second);
        if (clip.end <= start) continue;
        // Share one immutable byte buffer per asset, as in the offline mix.
        // Each restart still gets its own decoder and sample-accurate cursor.
        auto asset = assets_.find(clip.path);
        if (asset == assets_.end()) {
            Asset loaded;
            loaded.file = alpha::mediaAsset(directory, clip.path);
            if (!loaded.file.path.isEmpty()) {
                QFile file(loaded.file.path);
                if (file.open(QIODevice::ReadOnly)) loaded.bytes = file.readAll();
                if (file.error() != QFileDevice::NoError) loaded.bytes.clear();
            }
            asset = assets_.insert(clip.path, std::move(loaded));
        }
        if (asset->bytes.isEmpty()) continue;
        const HSTREAM source = BASS_StreamCreateFile(
            BASS_FILE_MEM, asset->bytes.constData(), 0, static_cast<QWORD>(asset->bytes.size()),
            BASS_STREAM_DECODE | BASS_STREAM_PRESCAN);
        if (!source) {
            debug_log::appendLine(debug_log::Channel::Audio, QStringLiteral("alpha_audio"),
                                  QStringLiteral("decode failed: %1").arg(clip.path));
            continue;
        }
        const QWORD offset = BASS_ChannelSeconds2Bytes(source, start - clip.start);
        const QWORD length = BASS_ChannelGetLength(source, BASS_POS_BYTE);
        if (offset && (offset >= length || !BASS_ChannelSetPosition(source, offset, BASS_POS_BYTE))) {
            BASS_StreamFree(source);
            continue;
        }
        const QWORD delay = BASS_ChannelSeconds2Bytes(mixer_, start - second);
        // Round both ends on the same sample grid as the next True/False.
        // A zero length means "play until EOF" to BASS, so discard empty cuts.
        const QWORD end = qIsFinite(clip.end)
            ? BASS_ChannelSeconds2Bytes(mixer_, clip.end - second) : 0;
        if ((qIsFinite(clip.end) && end <= delay)
            || !BASS_Mixer_StreamAddChannelEx(mixer_, source, BASS_MIXER_CHAN_ABSOLUTE,
                                              delay, end ? end - delay : 0)) {
            BASS_StreamFree(source);
            continue;
        }
        sources_.append(source);
    }

    if (sources_.isEmpty() || !BASS_Mixer_StreamAddChannel(master, mixer_,
            BASS_MIXER_CHAN_PAUSE | BASS_MIXER_CHAN_NORAMPIN)) {
        stop();
        return;
    }
    BASS_ChannelSetAttribute(mixer_, BASS_ATTRIB_FREQ, static_cast<float>(kMixSampleRate * rate));
    setGain(gain);
}

void BassMediaTrack::setGain(double gain)
{
    if (mixer_) BASS_ChannelSetAttribute(mixer_, BASS_ATTRIB_VOL, static_cast<float>(gain));
}

void BassMediaTrack::play()
{
    if (mixer_) BASS_Mixer_ChannelFlags(mixer_, 0, BASS_MIXER_CHAN_PAUSE);
}

void BassMediaTrack::pause()
{
    if (mixer_) BASS_Mixer_ChannelFlags(mixer_, BASS_MIXER_CHAN_PAUSE, BASS_MIXER_CHAN_PAUSE);
}

void BassMediaTrack::stop()
{
    if (!mixer_) return;
    BASS_StreamFree(mixer_);
    mixer_ = 0;
    for (const quint32 stream : std::as_const(sources_)) BASS_StreamFree(stream);
    sources_.clear();
    assets_.clear();
}

}  // namespace miacode::preview_audio
