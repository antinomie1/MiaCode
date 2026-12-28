#pragma once

#include "common/FileContentStamp.h"
#include "core/chart/alpha/AlphaSyntax.h"

#include <QDir>
#include <QFileInfo>
#include <limits>

namespace miacode::alpha {

// Even a lexically relative path can escape the chart folder via a symlink.
// Only hand a resolved local file to BASS or FFmpeg.
inline QString mediaFile(const QString& directory, QString relativePath)
{
    relativePath.replace(u'\\', u'/');
    if (directory.isEmpty() || relativePath.isEmpty() || relativePath.contains(u"..")
        || relativePath.contains(u':') || relativePath.contains(QChar::Null)
        || QDir::isAbsolutePath(relativePath)) return {};
    const QString root = QFileInfo(directory).canonicalFilePath();
    if (root.isEmpty()) return {};
    const QFileInfo file(QDir(root).filePath(relativePath));
    const QString resolved = file.canonicalFilePath();
    const QString prefix = root.endsWith(u'/') ? root : root + u'/';
    if (!file.isFile() || !file.isReadable() || !resolved.startsWith(prefix)) return {};
    return resolved;
}

// Both the resolved destination and its content can change while a chart
// is open. Reuse the same content check as the main song and background.
struct MediaAsset {
    QString path;
    QString stamp;
    bool operator==(const MediaAsset&) const = default;
};

inline MediaAsset mediaAsset(const QString& directory, const QString& relativePath)
{
    const auto file = mediaFile(directory, relativePath);
    return {file, fs::fileContentStamp(file)};
}

struct AudioClip {
    QString path;
    double start = 0;
    double end = std::numeric_limits<double>::infinity();
    bool operator==(const AudioClip&) const = default;
};

// Every AUDIO event ends the previous clip, including a replacement at
// exactly the same instant. Natural EOF is left to the decoder.
inline QVector<AudioClip> audioClips(const QVector<Event>& events)
{
    QVector<AudioClip> clips;
    for (const Event& event : events) {
        if (event.kind != Kind::Media || event.name != u"AUDIO") continue;
        if (!clips.isEmpty() && clips.back().start == event.second) clips.removeLast();
        if (!clips.isEmpty() && clips.back().end > event.second) clips.back().end = event.second;
        if (event.arguments.size() == 2) clips.append(AudioClip{event.arguments.at(1), event.second});
    }
    return clips;
}

}  // namespace miacode::alpha
