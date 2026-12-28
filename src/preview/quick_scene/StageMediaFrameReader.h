#pragma once

#include <QImage>
#include <QSize>
#include <QString>
#include <memory>

// Sequential video decoding with timestamp selection and cached still images.
class StageMediaFrameReader
{
public:
    StageMediaFrameReader();
    ~StageMediaFrameReader();
    StageMediaFrameReader(const StageMediaFrameReader&) = delete;
    StageMediaFrameReader& operator=(const StageMediaFrameReader&) = delete;

    // Read the video track duration without allocating a decoder. Used when
    // calculating the opacity left by an earlier overlay at a later event.
    static double localMp4Duration(const QString& path);
    bool open(const QString& path, const QSize& outputSize, QString* errorMessage, bool localMp4 = false);
    QImage frameAt(double seconds, QString* errorMessage);
    bool isStaticImage() const;
    double durationSeconds() const;

private:
    struct Data;
    std::unique_ptr<Data> d;
};
