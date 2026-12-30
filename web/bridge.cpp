// SPDX-License-Identifier: GPL-3.0-only
#include "core/chart/document/SimaiDocument.h"
#include "core/chart/parser/SimaiParser.h"
#include "core/chart/transform/ChartNormalization.h"
#include "core/analysis/MuriAnalyzer.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <cmath>

namespace {
QJsonArray paths(const QVector<QVector<QPointF>>& paths) {
    QJsonArray all;
    for (const auto& points : paths) {
        QJsonArray line;
        for (const auto& p : points) line.append(QJsonArray{p.x(),p.y()});
        all.append(line);
    }
    return all;
}
QJsonObject handle(const QJsonObject& q) {
    const QString input = q["text"].toString();
    SimaiDocument d = SimaiDocument::fromText(input);
    const int id = q["id"].toInt(5);
    const auto timing = miacode::simai::buildTimingMetadata(d);
    const auto cmd = q["cmd"].toString();
    if (cmd == "replace") {
        if (!SimaiDocument::isDifficultyId(id)) return {{"error","Invalid difficulty"}};
        d.ensureDifficulty(id).chart = q["chart"].toString();
        return {{"text", d.toText()}};
    }
    const auto* diff = d.difficulty(id);
    const auto chart = diff ? diff->chart : QString{};
    if (cmd == "normalize") {
        const auto result = miacode::chart_transform::normalizeChartText(chart, timing);
        if (!result.ok) return {{"error",result.errorMessage}};
        d.ensureDifficulty(id).chart = result.text;
        return {{"text",d.toText()}};
    }
    QJsonArray ids;
    for (int n : d.difficultyIds()) ids.append(n);
    auto p = SimaiParser::parseForTimeline(chart, timing);
    if (cmd == "muri") {
        QJsonArray issues;
        const auto a = MuriAnalyzer::analyze(p.noteMarkers);
        for (const auto& i : a.diagnostics) issues.append(QJsonObject{{"line",i.line},{"col",i.col},{"message",i.title+" "+i.detail},{"time",i.second}});
        return {{"issues",issues}};
    }
    auto v = SimaiParser::buildValidationReport(chart, SimaiValidationLocale::Chinese, timing);
    QJsonArray notes, issues;
    for (const auto& i : v.issues) issues.append(QJsonObject{{"line",i.line},{"col",i.col},{"message",i.displayMessage},{"error",i.severity==SimaiValidationSeverity::Error}});
    for (const auto& m : p.noteMarkers) {
        notes.append(QJsonObject{
            {"s",m.second},{"e",m.endSecond},{"trace",m.slideTraceSecond},{"kind",m.type},{"lane",m.lane},{"endLane",m.endLane},
            {"touch",m.touchPad},{"x",m.touchPoint.x()},{"y",m.touchPoint.y()},{"each",m.isEach},{"break",m.isBreak},{"hs",m.hsMultiplier},
            {"fake",m.fakeHead},{"hasHead",m.hasHeadStar},{"paths",paths(m.wifiLanePoints.isEmpty()?m.slideSegmentPoints:m.wifiLanePoints)},
            {"line",m.sourceLine},{"col",m.sourceCol}});
    }
    return {{"ids",ids},{"chart",chart},{"title",d.title},{"artist",d.artist},{"level",diff?diff->level:QString{}},
        {"first",d.first.toDouble()},{"seconds",p.durationSeconds},{"notes",notes},{"issues",issues},
        {"errors",v.errorCount},{"warnings",v.warningCount},{"alphaEvents",static_cast<int>(p.alphaEvents.size())}};
}
}
extern "C" const char* mia_request(const char* json) {
    static QByteArray output;
    const auto result = handle(QJsonDocument::fromJson(json).object());
    output = QJsonDocument(result).toJson(QJsonDocument::Compact);
    return output.constData();
}
