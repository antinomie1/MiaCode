#pragma once

#include <QImage>

namespace miacode::preview_skin {

// Same luma as MajdataViewAlpha's NoteColorTint shader. CPU use is limited
// to skin loading, for timeline icons and the TouchHold progress mask.
inline QImage mineGrayImage(const QImage& source)
{
    QImage image = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb color = row[x];
            const int gray = (299 * qRed(color) + 587 * qGreen(color) + 114 * qBlue(color) + 500) / 1000;
            row[x] = qRgba(gray, gray, gray, qAlpha(color));
        }
    }
    return image;
}

}  // namespace miacode::preview_skin
