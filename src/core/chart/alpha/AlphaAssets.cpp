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
                const QString& font = event.subtitle.font;
                if (font.endsWith(u".ttf", Qt::CaseInsensitive) || font.endsWith(u".otf", Qt::CaseInsensitive)) {
                    assets.insert(font);
                }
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
