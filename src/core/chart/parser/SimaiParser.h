#pragma once

#include <QString>
#include <QVector>

#include "core/chart/alpha/AlphaSyntax.h"
#include "core/chart/document/SimaiTimingMetadata.h"
#include "core/chart/model/TimelineData.h"

struct SimaiMessage {
    int line = 1;
    int col = 1;
    int endCol = 1;
    QString message;
};

// UTF-16 source spans in one stream, on the chart clock (before &first).
// The editor only asks for these on demand, never during normal playback.
struct SimaiAuthoringSlot {
    struct Item {
        int start;
        int length;
        bool delayed;
    };

    int start = 0;
    int end = 0;
    int notePosition = -1;
    int stream = 0;
    double second = 0.0;
    bool terminated = false;
    QVector<Item> items;

    bool valid() const { return notePosition >= 0; }
};

struct SimaiParseResult {
    bool ok = true;
    QVector<SimaiMessage> errors;
    QVector<SimaiMessage> warnings;
    QVector<double> measureLineSeconds;
    QVector<TimelineBeatMarker> beatMarkers;
    QVector<TimelineNoteMarker> noteMarkers;
    // Keep scalar HS events for source transforms. When they are the only
    // directives, hsMultiplier already drives the original renderer.
    QVector<miacode::alpha::Event> playbackEvents(double firstSeconds) const;
    QString alphaSource;
    QVector<miacode::alpha::Event> alphaEvents;
    double durationSeconds = 0.0;
    double exportStart = -1;
    double exportEnd = -1;
    QVector<TimelineBeatMarker> streamBeats;
};

enum class SimaiValidationLocale {
    English,
    Chinese,
    Japanese,
};

enum class SimaiValidationSeverity {
    Error,
    Warning,
};

struct SimaiValidationIssue {
    int line = 1;
    int col = 1;
    int endCol = 1;
    SimaiValidationSeverity severity = SimaiValidationSeverity::Error;
    QString rawMessage;
    QString displayMessage;
};

struct SimaiValidationReport {
    bool ok = true;
    int errorCount = 0;
    int warningCount = 0;
    int strictNoteCount = 0;
    int strictErrorCount = 0;
    QVector<SimaiValidationIssue> issues;
};

class SimaiParser
{
public:
    // Shares the hold parser's duration grammar without parsing a chart.
    static bool isValidHoldDurationSignature(const QString& signature);
    static QVector<SimaiAuthoringSlot> authoringSlots(const QString& text);
    static SimaiParseResult parseForTimeline(
        const QString& text,
        const miacode::simai::SimaiTimingMetadata& timingMetadata = miacode::simai::SimaiTimingMetadata());
    static SimaiParseResult validateSyntax(
        const QString& text,
        const miacode::simai::SimaiTimingMetadata& timingMetadata = miacode::simai::SimaiTimingMetadata());
    // Negative-HS compat switch (`<HS*-N>`). Enabled by default.
    static void setAllowNegativeHsEnabled(bool enabled);
    static bool allowNegativeHsEnabled();
    static void localizeValidationReport(SimaiValidationReport& report, SimaiValidationLocale locale);
    static SimaiValidationReport buildValidationReport(
        const QString& text,
        SimaiValidationLocale locale,
        const miacode::simai::SimaiTimingMetadata& timingMetadata = miacode::simai::SimaiTimingMetadata()
    );
};
