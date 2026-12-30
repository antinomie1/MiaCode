// SPDX-License-Identifier: GPL-3.0-only
// Native frame-by-frame FFmpeg export is unavailable in the browser.
// Retain synchronous still-image overlays without claiming video export.
#include "preview/quick_scene/StageMediaFrameReader.h"
#include <QImageReader>
struct StageMediaFrameReader::Data { QImage image; bool still=false; };
StageMediaFrameReader::StageMediaFrameReader() : d(std::make_unique<Data>()) {}
StageMediaFrameReader::~StageMediaFrameReader() = default;
double StageMediaFrameReader::localMp4Duration(const QString&) { return -1; }
bool StageMediaFrameReader::open(const QString& path,const QSize&,QString* error,bool localMp4) {
    d=std::make_unique<Data>();
    if (error) error->clear();
    if (path.isEmpty()) return true;
    QImageReader reader(path); reader.setAutoTransform(true);
    if (!localMp4 && reader.canRead()) {
        d->image=reader.read(); d->still=!d->image.isNull();
        if (!d->still && error) *error=reader.errorString();
        return d->still;
    }
    if (error) *error=QStringLiteral("Native frame-by-frame video decoding is unavailable in the browser");
    return false;
}
QImage StageMediaFrameReader::frameAt(double,QString*) { return d->image; }
bool StageMediaFrameReader::isStaticImage() const { return d->still; }
double StageMediaFrameReader::durationSeconds() const { return 0; }
