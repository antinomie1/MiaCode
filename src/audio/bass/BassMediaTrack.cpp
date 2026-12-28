#include "audio/bass/BassMediaTrack.h"

#include "audio/PreviewAudioMixConfig.h"
#include "common/DebugLog.h"

#include "bass.h"
#include "bassmix.h"

#include <QFile>
#include <QtMath>
#include <utility>

namespace miacode::preview_audio {

namespace {

HSTREAM openClip(const QString& file)
{
    const DWORD flags = BASS_STREAM_DECODE | BASS_STREAM_PRESCAN;
#ifdef Q_OS_WIN
    return BASS_StreamCreateFile(BASS_FILE_NAME, file.utf16(), 0, 0, flags | BASS_UNICODE);
#else
    return BASS_StreamCreateFile(BASS_FILE_NAME, QFile::encodeName(file).constData(), 0, 0, flags);
#endif
}

}  // namespace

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
    // An exact pause retains both the decoder cursor and all delayed starts.
    // Seek, chart change and rate change discard the mixer before reaching here.
    if (mixer_ || clips_.isEmpty() || !master || chartPath.isEmpty()) return;
    const QString directory = QFileInfo(chartPath).absolutePath();
    mixer_ = BASS_Mixer_StreamCreate(kMixSampleRate, kMixChannels,
        BASS_STREAM_DECODE | BASS_SAMPLE_FLOAT | BASS_MIXER_NONSTOP | BASS_MIXER_NOSPEAKER);
    if (!mixer_) return;

    for (const auto& clip : std::as_const(clips_)) {
        const double start = qMax(clip.start, second);
        if (clip.end <= start) continue;
        const auto file = alpha::mediaFile(directory, clip.path);
        if (file.isEmpty()) continue;
        const HSTREAM source = openClip(file);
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
        const QWORD span = qIsFinite(clip.end)
            ? BASS_ChannelSeconds2Bytes(mixer_, clip.end - start) : 0;
        if ((qIsFinite(clip.end) && span == 0)
            || !BASS_Mixer_StreamAddChannelEx(mixer_, source, BASS_MIXER_CHAN_ABSOLUTE, delay, span)) {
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
}

}  // namespace miacode::preview_audio
