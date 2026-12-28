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

    bool open(const QString& path, const QSize& outputSize, QString* errorMessage, bool localMp4 = false);
    QImage frameAt(double seconds, QString* errorMessage);
    bool isStaticImage() const;
    double durationSeconds() const;

private:
    struct Data;
    std::unique_ptr<Data> d;
};
