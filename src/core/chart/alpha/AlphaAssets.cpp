#include "core/chart/alpha/AlphaAssets.h"

#include "core/chart/alpha/AlphaMedia.h"
#include "core/chart/document/SimaiDocument.h"
#include "core/chart/document/SimaiTimingMetadata.h"
#include "core/chart/parser/SimaiParser.h"

#include <QSet>
#include <utility>

namespace miacode::alpha {

QMap<QString, QString> projectAssets(const SimaiDocument& document, const QDir& source)
{
    QSet<QString> assets;
    const auto timing = simai::buildTimingMetadata(document);
    for (int id : document.difficultyIds()) {
        const QString& chart = document.difficulty(id)->chart;
        if (!chart.contains(u"~[") && !(chart.contains(u'<') && chart.contains(u'*'))) continue;
        const auto parsed = SimaiParser::parseForTimeline(chart, timing);
        for (const auto& note : parsed.noteMarkers) {
            if (!note.headImagePath.isEmpty()) assets.insert(note.headImagePath);
            if (!note.trackImagePath.isEmpty()) assets.insert(note.trackImagePath);
        }
        for (const auto& event : parsed.alphaEvents) {
            if (event.kind == Kind::Media && event.arguments.size() > 1
                && event.arguments.first().compare(u"True", Qt::CaseInsensitive) == 0) {
                assets.insert(event.arguments.at(1));
            }
            if (event.kind == Kind::Text) {
                auto font = event.subtitle.font;
                font.replace(u'\\', u'/');
                const auto suffix = QFileInfo(font).suffix().toLower();
                if (suffix != u"ttf" && suffix != u"otf" && suffix != u"ttc") continue;
                if (QDir::isAbsolutePath(font)) continue;
                // Match the chart-local fallback used by the subtitle renderer.
                if (!font.startsWith(u"Fonts/", Qt::CaseInsensitive) && !QFileInfo(source.filePath(font)).isFile())
                    font.prepend(QStringLiteral("Fonts/"));
                assets.insert(font);
            }
        }
    }
    QMap<QString, QString> result;
    for (QString relative : std::as_const(assets)) {
        const QString path = mediaFile(source.absolutePath(), relative);
        if (!path.isEmpty()) result.insert(QDir::cleanPath(relative.replace(u'\\', u'/')), path);
    }
    return result;
}

}  // namespace miacode::alpha
