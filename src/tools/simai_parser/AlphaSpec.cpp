#include "core/scene/AlphaDisplayState.h"
#include "core/scene/AlphaFilterTimeline.h"
#include "core/scene/AlphaOverlayTimeline.h"
#include "core/scene/PreviewChartReviewLayerState.h"
#include "core/scene/PreviewFireworkTiming.h"
#include "core/scene/AlphaNoiseLayerState.h"
#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewFrameState.h"
#include "core/scene/PreviewTouchLayerState.h"
#include "core/scene/PreviewGuideLayerState.h"
#include "core/scene/PreviewJudgeFireworkLayerState.h"
#include "core/scene/PreviewTouchJudgeLayerState.h"
#include "core/scene/PreviewHeadLayerState.h"
#include <QLineF>
#include "core/analysis/MuriAnalyzer.h"
#include "core/chart/alpha/AlphaNotes.h"
#include "core/chart/alpha/AlphaMedia.h"
#include "core/chart/parser/SimaiCommentScan.h"
#include "core/chart/parser/SimaiParser.h"
#include "core/chart/transform/ChartBatchTransform.h"
#include "core/chart/transform/ChartNormalization.h"
#include "core/scene/PreviewProgressStatsCache.h"
#include "core/scene/PreviewSfxTimeline.h"
#include "core/scene/PreviewSceneConstants.h"
#include "core/scene/PreviewSceneMath.h"

#include <QCoreApplication>
#include <QTextStream>
#include <QtMath>
#include <utility>

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    int failures = 0;
    const auto expect = [&](bool ok, const QString& description) {
        if (ok) return;
        QTextStream(stderr) << description << Qt::endl;
        ++failures;
    };

    {
        using namespace miacode::preview::scene;
        const QPointF center(kLogicalCanvasCenter, kLogicalCanvasCenter);
        expect(visualNoteTokenAtLogicalPoint(center) == u"C" && visualNoteTokenAtLogicalPoint({0, 0}).isEmpty(),
               "center is C and the stage corners do not write notes");
        for (int lane = 1; lane <= 8; ++lane) {
            const auto outer = center + laneUnitVector(lane) * kLogicalDistanceEdge;
            expect(visualNoteTokenAtLogicalPoint(outer) == QString::number(lane),
                   "each sector picks its own key at the judgment line");
            for (const auto ring : QStringView(u"ABDE")) {
                const auto pad = padTokenForRing(ring, lane);
                expect(visualNoteTokenAtLogicalPoint(touchPadLogicalPoint(pad)) == pad,
                       "all touch sensor centers remain reachable");
            }
        }
    }

    using namespace miacode::preview_sfx_timeline;
    using namespace miacode::chart_transform;
    miacode::preview::scene::PreviewProgressStatsCache stats;
    QVector<Event> sfx;
    QVector<TouchholdSpan> holds;
    {
        using namespace miacode::preview::scene;
        const auto chart = SimaiParser::validateSyntax(QStringLiteral("(120){4}XB1[4:2]/B1,E"));
        const auto labels = buildPreviewChartReviewPreparedEvents(chart.noteMarkers, false, false, false, true);
        expect(chart.ok && labels.size() == 1 && labels.front().miss
               && labels.front().kind == PreviewChartReviewPreparedKind::SimpleTouch,
               "SHOWJUDGETEXT must preserve the grade of a blocked Touch");
    }

    {
        using namespace miacode::preview::scene;
        PreviewFrameState frame;
        frame.noteMarkers = SimaiParser::parseForTimeline(QStringLiteral("(120){4}1m/1,E")).noteMarkers;
        frame.muriAnalysisReport = MuriAnalyzer::analyze(frame.noteMarkers);
        stats.rebuild(frame.noteMarkers, frame.playbackMineContacts());
        expect(frame.muriAnalysisReport.mineMisses.size() == 1 && stats.hudStatsAt(1).combo == 2,
               "classic autoplay avoids the mine without hiding a physical contact from analysis");
        frame.muriRenderOptions.renderMode = RenderMode::MaimuriDxStyle;
        stats.rebuild(frame.noteMarkers, frame.playbackMineContacts());
        expect(stats.hudStatsAt(1).judgments.miss == 1, "a simulated press in the mine window is a miss");
    }

    {
        const auto decorated = QStringLiteral(
            "(120){4}1~[img/main.png],1m~[img/mine.png],1~[画像/夜（１）.jpg],1~[img/@{5}.jpg],"
            "1~[img/head.png]-5~[img/alpha.png][8:1]*-7~[img/omega.png][8:1],E");
        const auto rotated = transformChartText(decorated, ChartTransformOp::Rotate180);
        expect(rotated.contains(u"5~[img/@{5}.jpg]") && rotated.contains(u"5m~[img/mine.png]"),
               "image names cannot introduce modifiers or stream markers");
        for (const auto& text : {decorated, rotated, normalizeChartText(decorated).text}) {
            const auto result = SimaiParser::validateSyntax(text);
            const auto& notes = result.noteMarkers;
            expect(result.ok && notes.size() == 6 && notes[0].headImagePath == u"img/main.png"
                       && notes[1].isMine && notes[1].headImagePath == u"img/mine.png"
                       && notes[2].headImagePath == u"画像/夜（１）.jpg" && notes[3].headImagePath == u"img/@{5}.jpg",
                   "preserve skin annotations through chart operations");
            for (const auto& note : notes) {
                if (note.type != u"slide") continue;
                const bool first = note.endLane == 5 || note.endLane == 1;
                expect(note.headImagePath == u"img/head.png"
                           && note.trackImagePath == (first ? u"img/alpha.png" : u"img/omega.png"),
                       "same-head branches own separate track images");
            }
        }
        const auto mines = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}1mP35m[8:1],1mA3B5K7m[8:1],1dmQ05dm[8:1],E"));
        expect(mines.ok && mines.noteMarkers.size() == 3, "independent head and trail mine modifiers");
        for (const auto& note : mines.noteMarkers)
            expect(note.headMine && note.trackMine, "both halves must remain mines");
    }
    {
        for (const auto& token : {QStringLiteral("1~[星🌟.png]$$$"), QStringLiteral("1m~[img/mine.png]m"),
                                 QStringLiteral("A1~[星🌟.png]x"), QStringLiteral("A1~[星🌟.png]-E9[8:1]")}) {
            const auto line = QStringLiteral("2,") + token + QStringLiteral(",3,");
            const int at = token.endsWith(u']') ? line.indexOf(u'9') : line.lastIndexOf(u',', line.size() - 2) - 1;
            const auto bad = SimaiParser::validateSyntax(QStringLiteral("(120){4}\n") + line + QStringLiteral("\nE"));
            expect(bad.errors.size() == 1 && bad.errors[0].line == 2 && bad.errors[0].col == at + 1
                       && bad.errors[0].endCol == at + 1 && bad.noteMarkers.size() == 2,
                   "map diagnostics back to the UTF-16 source after ~[] in " + line);
        }
        const auto bad = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}A1bb,B1hh[8:1],Cbh[8:1]b,XA1[#NaN],XB1[0#0.25],E1h[#inf],D1h[4:-1],"
            "1dP35d[NaN##8:1],A1-A3[1e308##1e308],1~[img/tap.png]2,3,E"));
        expect(bad.errors.size() == 10 && bad.noteMarkers.size() == 1 && bad.noteMarkers[0].second == 5.,
               "invalid modifiers or lengths must not poison subsequent beats");
        const auto legacy = SimaiParser::validateSyntax(QStringLiteral("(120){4}1-5[-0.1##8:1],E"));
        expect(legacy.ok && legacy.noteMarkers.size() == 1 && legacy.noteMarkers[0].slideTraceSecond == 0.,
               "legacy slides retain their negative wait clamp");
        const auto lengths = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}B1h[0.2##4:1],XA1[#1e-3],1dh[0##180#4:1],1dh[#1e-3],E"));
        const auto& notes = lengths.noteMarkers;
        expect(lengths.ok && notes.size() == 4 && notes[0].endSecond == .5
                   && qAbs(notes[1].endSecond - .501) < 1e-8 && qAbs(notes[2].endSecond - 4. / 3.) < 1e-8
                   && qAbs(notes[3].endSecond - 1.501) < 1e-8, "shared Hold and X duration grammar");
    }

    const auto fake = SimaiParser::validateSyntax(QStringLiteral(
        "(120){4}<FAKE*True>1/1/1/2h[4:1]/Chf[4:1]/3-7[4:1]/4w8[4:1],E"));
    expect(fake.ok && fake.noteMarkers.size() == 7, "FAKE must leave visual notes intact");
    stats.rebuild(fake.noteMarkers);
    buildTimeline(fake.noteMarkers, 1, {}, &sfx, &holds);
    expect(stats.snapshotAt(5).totalCount == 0 && sfx.isEmpty() && holds.isEmpty(),
           "display-only notes must never reach the counter or audio mixer");
    expect(MuriAnalyzer::analyze(fake.noteMarkers).isEmpty(), "display-only notes cannot create Muri");

    const auto split = SimaiParser::validateSyntax(QStringLiteral(
        "(120){4},<FAKE*slide=True>1-5[4:1],<FAKE*slide=False,star=True>2-6[4:1],E"));
    const auto real = miacode::alpha::judgeableNotes(split.noteMarkers);
    stats.rebuild(split.noteMarkers);
    buildTimeline(split.noteMarkers, 1, {}, &sfx, &holds);
    expect(real.size() == 2 && real.front().type == u"tap" && !real.back().hasHeadStar,
           "a slide head and body have independent FAKE state");
    expect(stats.snapshotAt(5).totalCount == 2 && sfx.size() == 3,
           "one head answer, one judge and one slide cue");

    {
        const auto media = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<AUDIO*(True,se/a.wav)>,<AUDIO*(True,se/a.wav)>,"
            "<AUDIO*(True,b.mp3)><AUDIO*(True,c.ogg)>,<AUDIO*(False)>,"
            "<AUDIO*(True,d.wav)><AUDIO*(False)>,"
            "<PVOVERLAY*(True,media/a.png,8:1)>,(60){4}<PVOVERLAY*(False,8:1)>,E"));
        const auto clips = miacode::alpha::audioClips(media.alphaEvents);
        expect(media.ok && clips.size() == 3 && clips[0].start == 0 && clips[0].end == .5
            && clips[1].start == .5 && clips[1].end == 1 && clips[1].path == clips[0].path
            && clips[2].path == u"c.ogg" && clips[2].start == 1 && clips[2].end == 1.5,
            "AUDIO restarts and replacements must be exclusive, including simultaneous commands");
        expect(media.alphaEvents.size() == 9 && media.alphaEvents[7].curve.duration == .25
            && media.alphaEvents[8].curve.duration == .5, "PV transitions use the last BPM");
        const auto bad = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<AUDIO*(True,../a.wav)>,<PVOVERLAY*(True,/a.png)>,<AUDIO*(True,a.mp4)>,1,E"));
        expect(bad.errors.size() == 3 && bad.alphaEvents.isEmpty() && bad.noteMarkers.size() == 1,
            "invalid media is skipped without losing the following note");
    }
    {
        miacode::preview::scene::AlphaOverlayTimeline timeline;
        timeline.start(0, 0, 1);
        timeline.start(1, .5, 1);
        timeline.start(2, .75, .5);
        timeline.stop(1, 1);
        timeline.stop(1.25, .25);
        timeline.start(3, 2, .25, .5);
        timeline.start(4, 3, 1);
        const auto after = timeline.frameAt(3.25);
        expect(after.current == 4 && after.outgoing == -1 && after.currentAlpha == .25
            && timeline.frameAt(2.625).currentAlpha == .5 && timeline.frameAt(2.75).current == -1,
            "natural MP4 fade must restore the original PV before a later cut-in");
        timeline.start(5, 4, 0, .5);
        timeline.stop(4.5, .5);
        expect(timeline.frameAt(4.75).currentAlpha == .5 && timeline.frameAt(5).current == -1,
            "explicit stop transition wins over simultaneous natural EOF");
        const auto interrupted = timeline.frameAt(1);
        expect(interrupted.outgoing == 1 && interrupted.current == 2
            && interrupted.outgoingAlpha == .078125 && interrupted.currentAlpha == .40625
            && interrupted.backgroundCover == .8125 && timeline.frameAt(1.375).currentAlpha == .3046875
            && timeline.frameAt(1.5).current == -1,
            "seeking into interrupted PV replacements and overlapping fade-outs");
    }

    {
        const auto source = QStringLiteral(
            "(120){4}<TEXT*(\"first\nsecond, || @ { \\\"X\\\" <SV*8>\",8:1,0.1,-0.2,38,"
            "\"fonts/Serif=2.ttf\",1,Typewriter,8:1,00BBFF,Center)>"
            "<AUDIO*(True,\"se/声 1.ogg\")><PVOVERLAY*(True,\"video/副歌 [1].mp4\",8:1)>1,2,E");
        const int inside = source.indexOf(u"second");
        const int comma = source.lastIndexOf(u",2,E");
        expect(miacode::alpha::commandAt(source, inside) == source.indexOf(u'<')
            && miacode::simai::nextChartComma(source, inside) == comma
            && miacode::simai::previousChartComma(source, comma + 1) == comma,
            "commas and comment markers on caption continuation lines are text");
        const auto selection = normalizeChartSelectionText(source, inside, inside + 6);
        expect(selection.ok && selection.text == u"second", "do not edit part of a multiline command");
        for (const auto& chart : {source, normalizeChartText(source).text,
                                  transformChartText(source, ChartTransformOp::Rotate180)}) {
            const auto parsed = SimaiParser::validateSyntax(chart);
            const auto& events = parsed.alphaEvents;
            expect(parsed.ok && events.size() == 3 && parsed.noteMarkers.size() == 2
                && events[0].subtitle.text == u"first\nsecond, || @ { \"X\" <SV*8>"
                && events[0].subtitle.font == u"fonts/Serif=2.ttf"
                && events[0].subtitle.transition == .25 && events[0].subtitle.centered
                && events[1].arguments.value(1) == u"se/声 1.ogg"
                && events[2].arguments.value(1) == u"video/副歌 [1].mp4"
                && events[2].curve.duration == .25 && parsed.noteMarkers.back().second == .5,
                "quoted strings, fonts and relative media names survive rewrites: " + chart);
        }
    }
    {
        for (const auto& bad : {QStringLiteral("<GLITCH*(True,0.5,8:1)"),
                                QStringLiteral("<TEXT*(\"a,b\",2)"),
                                QStringLiteral("<SIZE*tap=(1,2,8:1,linear),hold=2")}) {
            const auto chart = QStringLiteral("(120){4}") + bad + QStringLiteral(",2,<SV*2>3,E");
            for (const auto& parsed : {SimaiParser::validateSyntax(chart), SimaiParser::parseForTimeline(chart)}) {
                expect(parsed.errors.size() == 1 && parsed.errors.front().col == 9
                    && parsed.beatMarkers.size() == 3 && parsed.alphaEvents.size() == 1
                    && parsed.alphaEvents.front().second == 1 && parsed.noteMarkers.size() == 2
                    && parsed.noteMarkers.front().second == .5 && parsed.noteMarkers.back().second == 1,
                    "an unfinished command cannot add beats or hide later notes: " + chart);
            }
        }
        const auto adjacent = SimaiParser::validateSyntax(QStringLiteral("(120){4}<SV*2<COLOR*FF6699>3,4,E"));
        expect(adjacent.errors.size() == 1 && adjacent.alphaEvents.size() == 1
            && adjacent.alphaEvents[0].kind == miacode::alpha::Kind::Color && adjacent.noteMarkers.size() == 2,
            "recover at the next command in this slot");
    }
    {
        const auto chart = QStringLiteral(
            "(120){4}\n<VIGNETTE*(False,1,True)>1,\n<VIGNETTE*(True,0.75,,False)>2,\n"
            "<SHOWCOMBOINFO*(bad)>3,\n<TEXT*(\"x\",font=wrong.woff)>4,\n"
            "<AUDIO*(True,\"../voice.ogg\")>5,\n<TEXT*(\"line\nnext\",index=-1)>6,E");
        const auto lines = chart.split(u'\n');
        const QVector<QPair<int, int>> locations{
            {2, int(lines[1].indexOf(u"True") + 1)}, {3, int(lines[2].indexOf(u",,") + 2)},
            {4, int(lines[3].indexOf(u"bad") + 1)}, {5, int(lines[4].indexOf(u"wrong") + 1)},
            {6, int(lines[5].indexOf(u"..") + 1)}, {8, int(lines[7].indexOf(u"-1") + 1)}};
        auto report = SimaiParser::buildValidationReport(chart, SimaiValidationLocale::English);
        expect(report.errorCount == locations.size() && report.strictNoteCount == 6,
            "report invalid options without suppressing the playable chart");
        for (const auto locale : {SimaiValidationLocale::English, SimaiValidationLocale::Chinese,
                                  SimaiValidationLocale::Japanese}) {
            SimaiParser::localizeValidationReport(report, locale);
            for (int i = 0; i < qMin(report.issues.size(), locations.size()); ++i) {
                const auto& issue = report.issues[i];
                expect(issue.line == locations[i].first && issue.col == locations[i].second
                    && !issue.rawMessage.isEmpty()
                    && issue.displayMessage.contains(issue.rawMessage) == (locale == SimaiValidationLocale::English),
                    "wrong Alpha source span or translation: " + issue.displayMessage);
            }
        }
        const auto options = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<VIGNETTE*(True,0.5,False)>1,<VIGNETTE*(True,0.75,8:1,)>2,"
            "<VIGNETTE*(Instant,0.5,8:1,False)>3,<VIGNETTE*(False,8:1)>4,E"));
        expect(options.ok && options.alphaEvents.size() == 4, "optional vignette gradient");
    }

    const auto source = QStringLiteral(
        "(120){256},<TEXT*(\"1, [ } > ||\",2)>,<SV*2>1,\n"
        "@{8}<COLOR*00ff00>3,4,\n{4}2,3,E");
    const auto parsed = SimaiParser::validateSyntax(source);
    for (const auto& variant : {normalizeChartText(source).text, raiseSubdivisionForSelection(source),
                                transformChartText(source, ChartTransformOp::MirrorLeftRight)}) {
        const auto check = SimaiParser::validateSyntax(variant);
        expect(check.ok && check.noteMarkers.size() == parsed.noteMarkers.size()
               && check.alphaEvents.size() == 3 && check.alphaEvents[0].subtitle.text == u"1, [ } > ||"
               && qAbs(check.alphaEvents[1].second - 4. / 256) < 1e-7
               && qAbs(check.alphaEvents[2].second - 6. / 256) < 1e-7, "transform shifted a command: " + variant);
    }
    {
        using namespace miacode::preview::scene;
        const auto motion = SimaiParser::parseForTimeline(QStringLiteral(
            "(120){4}<SV*0.5><COLOR*FF0000>,<SV*0><ALPHAV*(0,1,4:1,linear)>,<SV*1>1,E"));
        PreviewFrameState state;
        state.alphaEvents = motion.alphaEvents;
        state.noteMarkers = motion.noteMarkers;
        state.alphaScene = prepareAlphaScene(state);
        const auto& note = state.noteMarkers.front();
        state.playheadSeconds = .75;
        const auto middle = alphaRing(state, note);
        const auto look = alphaVisual(state, note);
        expect(look.color == QColor(Qt::red) && qAbs(look.opacity - .5) < 1e-6, "live alpha and frozen RGB");
        state.playheadSeconds = .95;
        expect(alphaRing(state, note).distance == middle.distance, "zero SV stops motion");
        state.playheadSeconds = .75;
        expect(alphaVisual(state, note).opacity == look.opacity, "seek is a function of chart time");
    }
    {
        const auto commands = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<FLASH*(True,1,1)><MOVE*(True,.3,-.2,2:1)><KALEIDOSCOPE*(True,0)>,"
            "<FADE*(True,1,1)><RIPPLE*(Instant,.7,4:1)>,<FLASH*(False,4:1)>,<TRAIL*(True,.4)>,E"));
        miacode::preview::scene::AlphaFilterTimeline filters;
        filters.sync(commands.alphaEvents);
        const auto after = filters.frameAt(1.25);
        expect(commands.ok && qAbs(after.flash + .125) < 1e-6 && after.ripple == 0
               && after.seedTrail && after.kaleidoscope == 1, "shared flash and fade channel, pre-roll and zero-angle kaleidoscope");
        const auto before = filters.frameAt(.75);
        expect(qAbs(before.flash - .125) < 1e-6 && qAbs(before.ripple - .7) < 1e-6
               && qAbs(before.ripplePhase - .25) < 1e-6
               && qAbs(before.movement.x() - .225) < 1e-6 && qAbs(before.movement.y() + .15) < 1e-6
               && !before.seedTrail, "beat durations, instant envelopes and frame transforms after a seek");
    }

    {
        using namespace miacode::preview::scene;
        const auto commands = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<JLINE*(FF0000,1)><INNERBRIGHTNESS*(0,1)><JUDGELINEEXPAND*(True,1,CCW)>"
            "<TEXT*(\"a\u0301b\",style=Typewriter,transition=1)><TEXT*(\"B\",0.25,index=1)>,"
            "<JLINE*(0000FF,1)><INNERBRIGHTNESS*(Default,4:1)><SHOWJUDGEINFO*(True,1)>,"
            "<JUDGELINEEXPAND*(False)><COMBODISPLAY*(DxScore)>,E"));
        expect(commands.ok, "display syntax");
        const auto displayAt = [&](double second) {
            PreviewFrameState frame;
            frame.alphaEvents = commands.alphaEvents;
            frame.render.backgroundBrightnessInner = .2;
            frame.playheadSeconds = second;
            applyAlphaDisplay(frame);
            return frame;
        };
        const auto end = displayAt(1.4).alphaDisplay;
        expect(end && !end->expanded && end->centerMode == u"DXSCORE", "instant display switches");
        const auto middle = displayAt(.75);
        const auto display = middle.alphaDisplay;
        expect(display && qAbs(middle.render.backgroundBrightnessInner - .4) < 1e-6
               && qAbs(display->lineColor.greenF() - .375) < .001
               && qAbs(display->judgeInfoOpacity - .25) < 1e-6
               && display->expanded && qAbs(display->expandDegrees + 16.875) < 1e-6,
               "interrupted display transitions and counter-clockwise expansion after a seek");
        PreviewFrameState hud;
        hud.render.showObjectStatsHud = true;
        hud.alphaEvents = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<SHOWCOMBOINFO*(False,1)>,<SHOWCOMBOINFO*(Default,4:1)>,E")).alphaEvents;
        hud.playheadSeconds = .75;
        expect(qAbs(alphaObjectStatsOpacity(hud) - .75) < 1e-6,
               "default restores the editor's statistics from an interrupted fade");
        hud.playheadSeconds = .5;
        expect(qAbs(alphaObjectStatsOpacity(hud) - .5) < 1e-6, "seek during native statistics fade");
        const auto judgeEvents = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<SHOWJUDGETEXT*(False,1)>,<SHOWJUDGETEXT*(True,1)>,"
            "<SHOWJUDGETEXT*(Default,4:1)>,E")).alphaEvents;
        const auto labels = [&](double time, RenderMode mode = RenderMode::Native) {
            PreviewFrameState frame;
            frame.alphaEvents = judgeEvents;
            frame.muriRenderOptions.renderMode = mode;
            frame.muriRenderOptions.showChartReviewTouchJudgeOverlay = true;
            frame.muriRenderOptions.showChartReviewSlideJudgeOverlay = true;
            frame.muriRenderOptions.showChartReviewTapJudgeOverlay = false;
            frame.muriRenderOptions.showChartReviewBreakJudgeOverlay = false;
            frame.playheadSeconds = time;
            applyAlphaDisplay(frame);
            return frame;
        };
        const auto restored = labels(1.6).muriRenderOptions;
        expect(restored.showChartReviewSlideJudgeOverlay && restored.showChartReviewTouchJudgeOverlay
               && !restored.showChartReviewTapJudgeOverlay && !restored.showChartReviewBreakJudgeOverlay,
               "Default restores individual judge visibility");
        const auto onReturn = labels(1.25).alphaDisplay;
        const auto onHide = labels(.25).alphaDisplay;
        const auto dx = labels(.25, RenderMode::MaimuriDxStyle).alphaDisplay;
        expect(onReturn && onHide && dx
               && onReturn->slideJudgeOpacity == .875 && onReturn->touchJudgeOpacity == .875
               && onReturn->breakJudgeOpacity == .25 && onReturn->tapJudgeOpacity == .25
               && onHide->slideJudgeOpacity == .75 && onHide->tapJudgeOpacity == 0
               && dx->tapJudgeOpacity == .75 && dx->slideJudgeOpacity == .75,
               "SHOWJUDGETEXT includes slide results without flashing hidden labels during fades");
        const auto early = displayAt(.2).alphaDisplay;
        expect(early && early->captions.size() == 2 && early->captions[0].subtitle.text == u"a\u0301"
               && display && display->captions.size() == 1, "subtitle channels and grapheme boundaries");
    }

    {
        const QString source = QStringLiteral(
            "(120){4}A1<A3<A5[4:1],A1<<<E5[4:1],1P35[4:1],1rp3[4:1],"
            "5Q9A1P98CQ49K5[8:1],1A3B5K7[8:1],1>5K4[8:1],B1CKE5[8:1],E");
        for (const auto& chart : {source, normalizeChartText(source).text,
                                  transformChartText(source, ChartTransformOp::MirrorUpDown)}) {
            const auto p = SimaiParser::validateSyntax(chart);
            int paths = 0;
            for (const auto& note : p.noteMarkers) {
                if (note.type != u"slide") continue;
                ++paths;
                expect(!note.slideSegmentPoints.isEmpty() && !note.slideJudgeSequences.isEmpty()
                           && note.endSecond > note.slideTraceSecond, "missing path geometry or judgment");
            }
            expect(p.ok && paths == 8, "extended slide did not round trip: " + chart);
        }
        const auto bad = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}A1-A3[4:1]-B5[8:1],1P09K5[4:1],1Q9P0K4[4:1],E"));
        expect(bad.errors.size() == 3, "mixed touch timing or impossible SlideCode orbits");
    }
    {
        const auto chart = QStringLiteral("(120){4}1d/1/1d-5d[4:1],2dh[8:1],E");
        const auto p = SimaiParser::validateSyntax(chart);
        int offsetLanes = 0;
        for (const auto& marker : p.noteMarkers)
            if (marker.dZone) ++offsetLanes;
        expect(p.ok && offsetLanes == 3, "D lanes are independent of ordinary lanes");
        const auto mirrored = transformChartText(chart, ChartTransformOp::MirrorLeftRight);
        expect(mirrored.contains(u"1d/8/1d-5d") && mirrored.contains(u"8dh") &&
                   SimaiParser::validateSyntax(mirrored).ok, "D lane reflection: " + mirrored);
        expect(!SimaiParser::validateSyntax(QStringLiteral("(120){4}2dd,E")).ok,
               "only one d immediately after the key is legal");
    }
    {
        using miacode::preview::scene::fireworkTriggerSecond;
        const auto chart = QStringLiteral("(120){4}1f,3hf[4:1],5f-7[8:1],E");
        const auto parsed = SimaiParser::validateSyntax(chart);
        expect(parsed.ok && parsed.noteMarkers.size() == 3
                   && fireworkTriggerSecond(parsed.noteMarkers[0]) == 0.
                   && fireworkTriggerSecond(parsed.noteMarkers[1]) == 1.
                   && fireworkTriggerSecond(parsed.noteMarkers[2]) == 1., "firework triggers");
        const auto bad = SimaiParser::validateSyntax(QStringLiteral("(120){4}1ff,1-5f[4:1],E"));
        expect(bad.errors.size() == 2, "reject duplicate and misplaced fireworks");
    }
    {
        const auto shake = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<SHAKE*(True,0.5,12,,0.2)>,<SHAKE*(True,0.5,12,30,8:1)>,E"));
        expect(shake.ok && shake.alphaEvents.size() == 2, "SHAKE with omitted and explicit angle");
    }
    {
        const auto chart = QStringLiteral(
            "(120){4}1~[skin/tap.png]~[5-7[4:2]],1xh[2:1]~[1<5[4:2]],"
            "E1~[4.8]/A5~[4.8]b,1~[img/star.png]-5~[img/arrow.png][4:2],E");
        for (const auto& text : {chart, normalizeChartText(chart).text,
                                  transformChartText(chart, ChartTransformOp::MirrorLeftRight)}) {
            const auto parsed = SimaiParser::validateSyntax(text);
            const auto& notes = parsed.noteMarkers;
            expect(parsed.ok && notes.size() == 5 && notes[0].borrowedPath
                       && notes[0].headImagePath == u"skin/tap.png" && notes[1].carrierHoldSeconds == 1.
                       && notes[1].endSecond == 1.5 && notes[2].touchRadius == 4.8
                       && notes[4].headImagePath == u"img/star.png" && notes[4].trackImagePath == u"img/arrow.png",
                   "decorated notes must survive transforms: " + text);
            expect(miacode::alpha::judgeableNotes(notes).size() == 3, "only trajectory carriers are display-only");
            stats.rebuild(notes);
            expect(stats.snapshotAt(5).totalCount == 4, "real slide counts as head and body");
        }
        const auto bad = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}C~[3.5],1~[1w5[8:1]],A3~[11],2~[../tap.png],E"));
        expect(bad.errors.size() == 4, "reject unsafe images, bad distances and Wifi carriers");
    }
    {
        using namespace miacode::preview::scene;
        const auto source = QStringLiteral("(120){4},XD1[8:1]/XC[1:0]/XA1,XE8[#0.3],E");
        const auto zones = SimaiParser::validateSyntax(source);
        expect(zones.ok && zones.noteMarkers.size() == 4, "noise events parse independently");
        expect(miacode::alpha::judgeableNotes(zones.noteMarkers).isEmpty(), "no noise in Muri");
        stats.rebuild(zones.noteMarkers);
        buildTimeline(zones.noteMarkers, 1, {}, &sfx, &holds);
        expect(stats.snapshotAt(2).totalCount == 0 && sfx.isEmpty() && holds.isEmpty(),
               "noise cannot generate sound or add to the score");
        PreviewFrameState frame;
        frame.noteMarkers = zones.noteMarkers;
        AlphaNoiseLayerState noise;
        noise.sync(&frame);
        frame.playheadSeconds = .75;
        expect(!noise.evaluate(frame) || noise.evaluate(frame)->active.isEmpty(),
               "half-open intervals exclude the end");
        frame.playheadSeconds = .5;
        const auto on = noise.evaluate(frame);
        expect(on && !on->active.isEmpty(), "seek into a noise span");
        const auto bad = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}XD9[8:1],XC4,XB3[#-1],XA2[0:2],1,E"));
        expect(bad.errors.size() == 4 && bad.noteMarkers.size() == 1
                   && bad.noteMarkers[0].second == 2., "reject bad sensors and preserve later slots");
        const auto rotated = transformChartText(source, ChartTransformOp::Rotate180);
        expect(rotated.contains(u"XD5[8:1]/XC[1:0]/XA5,XE4[#0.3]"), "noise rotation: " + rotated);
    }
    {
        // External buttons use A, while D and the other touch pads gate independently.
        const auto blocked = SimaiParser::validateSyntax(QStringLiteral(
            "(120){8},XA1[4:1]/1f/1d,XD2[4:1]/2d/2,XC[4:1]/C,1,E"));
        stats.rebuild(blocked.noteMarkers);
        const auto end = stats.hudStatsAt(2.);
        expect(blocked.ok && end.totalNotes == 6 && end.judgments.miss == 3
                   && end.combo == 0 && end.judgedCount() == 6,
               "gated touch resolves after the later button");
        expect(stats.hudStatsAt(.39).judgments.miss == 0 && stats.hudStatsAt(.41).judgments.miss == 1
                   && stats.hudStatsAt(1.).combo == 1 && stats.hudStatsAt(1.07).judgments.miss == 3,
               "seeking restores head windows and combo");
        buildTimeline(blocked.noteMarkers, 1, {}, &sfx, &holds);
        int answers = 0, hits = 0;
        for (const auto& event : std::as_const(sfx)) {
            answers += event.kind == u"answer";
            hits += event.kind == u"judge";
        }
        expect(answers == 6 && hits == 3 && sfx.size() == 9, "no hit or firework SFX for missed input");
        const auto report = MuriAnalyzer::analyze(blocked.noteMarkers);
        int conflicts = 0;
        for (const auto& diagnostic : report.diagnostics)
            conflicts += diagnostic.detailKind == MuriDetailKind::NoiseBlocked;
        expect(conflicts == 3 && report.mineMisses.isEmpty(), "X conflicts must not be interpreted as mines");
    }
    {
        const auto overlap = SimaiParser::validateSyntax(QStringLiteral(
            "(120){8},XA1[4:1],XA1[4:1]/1/1m,1,1,XD3[1:0]/3d,XA4[384:1]/4,XA5/5,E"));
        stats.rebuild(overlap.noteMarkers);
        expect(overlap.ok && stats.hudStatsAt(1.25).judgments.miss == 2
                   && stats.hudStatsAt(1.25).combo == 2, "same-pad union, half-open end and zero length");
        expect(stats.hudStatsAt(1.504).judgedCount() == 5 && stats.hudStatsAt(1.506).judgedCount() == 6
                   && stats.hudStatsAt(1.76).combo == 3 && stats.hudStatsAt(1.77).combo == 4,
               "short and default gates retry the head");
        expect(MuriAnalyzer::analyze(overlap.noteMarkers).mineMisses.isEmpty(),
               "an input rejected by X cannot detonate a mine");
        const auto star = SimaiParser::validateSyntax(QStringLiteral("(120){4},XA1[8:1]/1-5[4:1],E"));
        stats.rebuild(star.noteMarkers);
        buildTimeline(star.noteMarkers, 1, {}, &sfx, &holds);
        expect(star.ok && stats.hudStatsAt(2.).judgments.miss == 1 && stats.hudStatsAt(2.).combo == 1
                   && sfx.size() == 2 && sfx.back().kind == u"slide", "a blocked head leaves its real track");
    }
    {
        const auto sustain = SimaiParser::validateSyntax(QStringLiteral(
            "(120){8},2h[4:2]/B3h[4:2],XA2[4:1]/XB3[4:1],,,,XA5[4:1],5h[4:2],,,,XB1[4:3]/B1h[4:2],E"));
        stats.rebuild(sustain.noteMarkers);
        const auto grades = stats.hudStatsAt(5.).judgments;
        expect(sustain.ok && grades.good == 3 && grades.fast() == 2 && grades.late == 1 && grades.miss == 1,
               "hold recovery, interruption and full gate");
        buildTimeline(sustain.noteMarkers, 1, {}, &sfx, &holds);
        expect(holds.size() == 2 && qAbs(holds[1].startSecond - holds[0].endSecond - .5) < 1e-6,
               "both audio paths stop and resume the touch-hold voice");
        const auto group = SimaiParser::validateSyntax(QStringLiteral("(120){4},XA1[4:1]/A1/B1/C,E"));
        stats.rebuild(group.noteMarkers);
        expect(group.ok && stats.hudStatsAt(.5).combo == 3, "touch majority resolves blocked group members");
        const auto stream = SimaiParser::validateSyntax(QStringLiteral("(120){4}\n@{4}XA1[4:1],\n1,E"));
        stats.rebuild(stream.noteMarkers);
        expect(stream.ok && stats.hudStatsAt(1.).judgments.miss == 1, "X in a parallel stream gates the main clock");
    }
    {
        using namespace miacode::preview::scene;
        const auto streams = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}\n@{4}<FAKE*each=True>1,3/4,\n<FAKE*each=True>2,5,E"));
        expect(streams.ok && streams.noteMarkers.size() == 5, "independent Each state");
        for (const auto& note : streams.noteMarkers) {
            expect(note.isEach && note.fakeHead == (note.lane == 3 || note.lane == 4),
                   "Each commands use the local stream before visual grouping");
        }
        const auto source = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<COLOR*each=FF0000>1-5[2:1]*-3[2:1],2/3-7[4:1],E"));
        for (const auto& marker : source.noteMarkers) {
            if (marker.type != u"slide") continue;
            expect(marker.slideEach != miacode::alpha::noteKey(marker, miacode::alpha::Target::Slide).each,
                   "the trail's yellow skin and typed Each controls are independent");
        }
        const auto load = [&](const QString& chart) {
            const auto result = SimaiParser::validateSyntax(chart);
            expect(result.ok && result.noteMarkers.size() == 1, "single-note visual fixture " + chart);
            PreviewFrameState state;
            state.render.tapFlowSpeed = state.render.touchFlowSpeed = 7.5;
            state.alphaEvents = result.alphaEvents;
            state.noteMarkers = result.noteMarkers;
            state.alphaScene = prepareAlphaScene(state);
            return state;
        };
        auto chain = load(QStringLiteral("(120){4}<SV*slide=1>,,1-4[4:1]-7[4:1],,<SV*slide=3>,,E"));
        for (double t : {2.25, 1.75, 2.0}) {
            chain.playheadSeconds = t;
            expect(qAbs(alphaSlideSecond(chain, chain.noteMarkers.value(0)) - t) < 1e-6,
                   "each connected segment completes on its own authored beat");
        }
        auto unequal = load(QStringLiteral("(120){4}<SV*slide=1>,,1-5[4:1]-7[4:1],,<SV*slide=2>,,E"));
        const auto& marker = unequal.noteMarkers.front();
        const auto joint = marker.slideSegmentShootSeconds.value(1, -1);
        unequal.playheadSeconds = 2.05;
        const double beforeJoint = alphaSlideSecond(unequal, marker);
        unequal.playheadSeconds = 2.15;
        const double afterJoint = alphaSlideSecond(unequal, marker);
        // This path has 19 and 13 arrows. The native geometry already
        // apportions the authored second by the two full chord lengths.
        unequal.playheadSeconds = 1.5 + 19.0 / 32;
        expect(beforeJoint < joint && joint < afterJoint
                   && qAbs(alphaSlideSecond(unequal, marker) - joint) < 1e-4,
               "map the arrow-length joint onto the native segment boundary");

        const auto hidden = [&](const PreviewFrameState& frame, double t) {
            return alphaHiddenArrows(frame, frame.noteMarkers.value(0), t);
        };
        const auto splitAt = unequal.noteMarkers.front().slideSegmentShootSeconds.value(1);
        expect(hidden(unequal, 1.5 + (splitAt - 1.5) * .55) == 6
               && hidden(unequal, splitAt + (2.5 - splitAt) * .52) == 21
               && hidden(unequal, 1.51) == 0,
               "SV slide arrows erase in local steps on both sides of a joint and rewind");
        auto wifi = load(QStringLiteral("(120){4}<SV*slide=1>,,1w5[2:1],,,E"));
        expect(hidden(wifi, 2.) == 5, "WiFi removes the indexed bar too");
        wifi.muriRenderOptions.renderMode = RenderMode::EraseByArea;
        auto ordinary = load(QStringLiteral("(120){4},,1-5[2:1],,,,<SV*slide=1>,E"));
        auto reset = load(QStringLiteral("(120){4}<SV*slide=2>,<SV*slide=NULL>,1-5[2:1],,,,E"));
        auto custom = load(QStringLiteral("(120){4}<SV*slide=1>,,1P35[4:1],,,,E"));
        expect(!hidden(wifi, 2.) && !hidden(ordinary, 2.) && !hidden(reset, 2.) && !hidden(custom, 1.75),
               "preserve native trim modes, unaffected slides and generated paths");

        auto trail = load(QStringLiteral("(120){4},,<HS*slide=(0.5,2,1,linear)>1-5[2:1],,,E"));
        const auto slide = trail.noteMarkers.value(0);
        const auto timing = alphaTrackTiming(trail, slide);
        const double lead = timing.appearLeadInSeconds;
        const double speed = 107.25 / (71.4184491 * qPow(7.5 + .9975, -.985558604));
        const auto integral = [](double t) { return .5 * t + .75 * t * t; };
        trail.playheadSeconds = slide.second - .5 * lead;
        expect(lead > 0 && lead < 1 && qAbs(integral(lead) * speed - 3.926913) < 1e-5
                   && qAbs(alphaTrackOpacity(trail, slide, timing) - integral(lead / 2) / integral(lead)) < 1e-5,
               "a slide HS ramp integrates its fade independently from the movement clock");

        auto style = load(QStringLiteral(
            "(120){4}<COLOR*tap=FF0000><SIZE*tap=2><ALPHA*tap=0.9>,"
            "<COLORV*00BBFF><SIZEV*0.5><ALPHAV*0.3>,1,<COLORV*NULL><SIZEV*NULL><ALPHAV*NULL>,E"));
        style.playheadSeconds = .75;
        const auto live = alphaVisual(style, style.noteMarkers.value(0));
        style.playheadSeconds = 1.5;
        const auto fixed = alphaVisual(style, style.noteMarkers.value(0));
        expect(live.color == QColor("#00BBFF") && live.sizeX == .5 && live.opacity == .3
                   && fixed.color == QColor(Qt::red) && fixed.sizeX == 2 && fixed.opacity == .9,
               "live overrides release back to the note's original typed values");

        auto touch = load(QStringLiteral("(120){4}<SV*touchhold=-1>,,A1h[2:1],<SV*touchhold=0>,E"));
        const auto touchHold = touch.noteMarkers.value(0);
        const double approach = 3.209385682 * qPow(7.5, -.9549621752);
        expect(qAbs(alphaAppearance(touch, touchHold) - (touchHold.second - approach)) < 1e-5,
               "a reversed Touch can approach from either side of its scroll threshold");
        touch.playheadSeconds = 1.75;
        expect(qAbs(alphaTouchHoldElapsed(touch, touchHold) + .5) < 1e-6,
               "TouchHold progress stops on SV zero without moving its judge time");

        auto reverse = load(QStringLiteral(
            "(120){4},,,,<SV*-1><COLOR*touch=FF0000><SIZE*touch=2><ALPHA*touch=0.4>,,B4,E"));
        reverse.skin.touchJustImage = QImage(128, 128, QImage::Format_ARGB32_Premultiplied);
        const auto just = [&](double time) {
            reverse.playheadSeconds = time;
            const auto parts = buildPreviewTouchLayerState(
                reverse, PreviewActiveMarkerView(reverse.noteMarkers), QRectF(0, 0, 540, 540)).sprites;
            return parts.size() == 1 && parts.first().image == &reverse.skin.touchJustImage
                && parts.first().width == 64 && !parts.first().tint.isValid()
                && qAbs(parts.first().opacity - .4) < 1e-6;
        };
        expect(just(1.5) && !just(.97) && just(.99) && just(2.9) && !just(3.1),
               "Touch JUST survives an SV reversal and follows alpha only, including seeks");
        auto classic = load(QStringLiteral("(120){4}<HS*2>,,B4,E"));
        classic.skin.touchJustImage = reverse.skin.touchJustImage;
        classic.playheadSeconds = .99;
        expect(!classic.noteMarkers.first().alphaTouchLayout
                   && buildPreviewTouchLayerState(classic, PreviewActiveMarkerView(classic.noteMarkers),
                                                  QRectF(0, 0, 540, 540)).sprites.isEmpty(),
               "a classic scalar HS chart does not acquire a JUST frame");

        auto hold = load(QStringLiteral("(120){4}<BOUNCE*hold=1>,,1h[16:1],E"));
        const auto h = hold.noteMarkers.value(0);
        const auto length = [&](double second) {
            hold.playheadSeconds = second;
            return alphaRing(hold, h).distance - alphaRing(hold, h, true).distance;
        };
        const double full = length(.25);
        expect(full > 0 && qAbs(length(.5) - full) < 1e-5 && qAbs(length(1.0625) - full / 2) < 1e-5,
               "a bouncing Hold retains its authored length until the head lands");
    }
    {
        const auto alpha = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<SV*1>1`2/3`4,5``6,7,E"));
        const auto plain = SimaiParser::parseForTimeline(QStringLiteral("(120){4}1`2,3,E"));
        expect(alpha.ok && alpha.noteMarkers.size() == 7 && alpha.noteMarkers[1].second == 1./64
                   && alpha.noteMarkers[2].second == 1./64 && alpha.noteMarkers[3].second == 2./64
                   && alpha.noteMarkers[4].second == .5 && alpha.noteMarkers[5].second == .5 + 2./64
                   && alpha.noteMarkers[6].second == 1., "Alpha backticks are local to one slot");
        expect(plain.noteMarkers.size() == 3 && plain.noteMarkers[1].second == 0.
                   && plain.noteMarkers[2].second == .5, "legacy Each separation is unchanged");
    }
    {
        const auto flip = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}<FLIP*(True,45)>1,<FLIP*(False)>2,<FLIP*(Instant,30,8:1)>3,E"));
        miacode::preview::scene::AlphaFilterTimeline effects;
        effects.sync(flip.alphaEvents);
        expect(flip.ok && effects.frameAt(.2).mirrored && !effects.frameAt(.5).mirrored
                   && effects.frameAt(1.1).mirrored && !effects.frameAt(1.3).mirrored,
               "FLIP switches are instantaneous and finite envelopes expire");
        expect(!SimaiParser::validateSyntax(QStringLiteral("(120){4}<FLIP*(True,45,1)>1,E")).ok,
               "FLIP cannot tween");
    }
    {
        const auto path = QStringLiteral("(120){4}A1<Cb[4:1],A1<C-B5[4:1],E");
        expect(SimaiParser::validateSyntax(path).ok, "centre endpoint followed by a modifier or shape");
        const auto mixed = QStringLiteral("(120){4}1dw5[4:1],1ds5[4:1],E");
        expect(transformChartText(mixed, ChartTransformOp::MirrorLeftRight) == mixed,
               "an unrepresentable mirror must not corrupt a D/key fan or thunder slide");
    }
    {
        const auto chart = QStringLiteral("(120){4}1$,2$$,3$b$,E");
        for (const auto& text : {chart, normalizeChartText(chart).text,
                                  transformChartText(chart, ChartTransformOp::Rotate180)}) {
            const auto stars = SimaiParser::validateSyntax(text);
            expect(stars.ok && stars.noteMarkers.size() == 3 && stars.noteMarkers[0].tapUsesStarMaterial
                       && !stars.noteMarkers[0].tapStarDouble && stars.noteMarkers[1].tapStarDouble
                       && stars.noteMarkers[2].tapStarDouble && stars.noteMarkers[2].isBreak,
                   "a second dollar rotates one star: " + text);
        }
        const auto bad = SimaiParser::validateSyntax(QStringLiteral("(120){4}1$$$,2,E"));
        expect(bad.errors.size() == 1 && bad.noteMarkers.size() == 1,
               "a third star modifier is invalid and must not suppress the next note");
    }
    {
        using namespace miacode::preview::scene;
        const auto queued = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4},,{32}A1,<FAKE*True>A1~[3],"
            "<FAKE*False><ALPHA*touch=0.4>A1~[2],<ALPHA*touch=0.8>A1~[1],"
            "{8},,,<ALPHAV*touch=0.25>{4},,{32}A1,"
            "<FAKE*True>A1~[3],<FAKE*False>A1~[2],A1~[1],E"));
        PreviewFrameState frame;
        frame.noteMarkers = queued.noteMarkers;
        frame.alphaEvents = queued.alphaEvents;
        frame.render.touchFlowSpeed = 7.5;
        frame.alphaScene = prepareAlphaScene(frame);
        auto& skin = frame.skin;
        skin.touchPointImage = skin.touchCornerImage = skin.touchBorder2Image = skin.touchBorder3Image
            = QImage(12, 12, QImage::Format_ARGB32_Premultiplied);
        const auto check = [&](double time, double secondAlpha, double thirdAlpha) {
            frame.playheadSeconds = time;
            const auto layer = buildPreviewTouchLayerState(
                frame, PreviewActiveMarkerView(frame.noteMarkers), QRectF(0, 0, 540, 540));
            bool second = false, third = false;
            for (const auto& sprite : layer.sprites) {
                const auto radius = QLineF(QPointF(270, 270), sprite.center).length();
                if (sprite.image == &skin.touchBorder2Image)
                    second = qAbs(radius - 100.) < .001 && qAbs(sprite.opacity - secondAlpha) < .001;
                if (sprite.image == &skin.touchBorder3Image)
                    third = qAbs(radius - 50.) < .001 && qAbs(sprite.opacity - thirdAlpha) < .001;
            }
            return second && third && layer.sprites.size() == 22;
        };
        expect(queued.ok && check(2.93, .25, .25) && check(.93, .4, .8),
               "queued Touch borders follow their own position and alpha, skipping display-only Touches");
        const auto reversed = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4},,{32}<HS*touch=2>A1~[1],<HS*touch=0.5>A1~[2],E"));
        frame.noteMarkers = reversed.noteMarkers;
        frame.alphaEvents = reversed.alphaEvents;
        frame.alphaScene = prepareAlphaScene(frame);
        frame.playheadSeconds = .93;
        const auto layer = buildPreviewTouchLayerState(
            frame, PreviewActiveMarkerView(frame.noteMarkers), QRectF(0, 0, 540, 540));
        bool fastIsSecond = false;
        for (const auto& sprite : layer.sprites) {
            if (sprite.image == &skin.touchBorder2Image)
                fastIsSecond = qAbs(QLineF(QPointF(270, 270), sprite.center).length() - 50.) < .001;
        }
        expect(reversed.ok && fastIsSecond,
               "a slower Touch can enter the overlap queue before the first hit");
    }
    {
        using namespace miacode::preview::scene;
        const auto chart = SimaiParser::validateSyntax(QStringLiteral("(120){4},,<FAKE*True>1/3/5/C,E"));
        PreviewFrameState frame;
        frame.noteMarkers = chart.noteMarkers;
        frame.alphaEvents = chart.alphaEvents;
        frame.alphaScene = prepareAlphaScene(frame);
        auto& skin = frame.skin;
        skin.touchPointEachImage = skin.touchCornerEachImage = skin.touchJustImage = skin.tapEachImage
            = skin.noteGuideEachImage = skin.noteGuideEachLine4Image
            = QImage(32, 32, QImage::Format_ARGB32_Premultiplied);
        const QRectF square(0, 0, 540, 540);
        const PreviewActiveMarkerView markers(frame.noteMarkers);
        const auto count = [&](double time, int taps, int guides, int touches) {
            frame.playheadSeconds = time;
            return buildPreviewHeadLayerState(frame, markers, square).sprites.size() == taps
                && buildPreviewGuideLayerSprites(frame, markers, square).size() == guides
                && buildPreviewTouchLayerState(frame, markers, square).sprites.size() == touches;
        };
        expect(chart.ok && count(.99, 3, 4, 6) && count(1.15 + 1e-12, 3, 3, 6)
                   && count(1.151, 0, 0, 0) && count(1.1, 3, 3, 6),
               "FAKE heads, arcs and JUST survive the exact miss boundary; Each connectors stop at the beat");
    }
    {
        using namespace miacode::preview::scene;
        const QPointF center(270, 270);
        const auto atRadius = [&](QPointF point, double r) {
            return qAbs(QLineF(center, point).length() - r) < 1e-5;
        };
        const auto scalar = SimaiParser::parseForTimeline(
            QStringLiteral("(120){4}<HS*1.35>1,<HS*0.6>2-6[4:2],<HS*-1>A1,E"));
        expect(scalar.ok && scalar.alphaEvents.size() == 3 && scalar.playbackEvents(1.).isEmpty()
                   && scalar.noteMarkers.at(1).hsMultiplier == .6 && scalar.noteMarkers.last().hsMultiplier == -1.,
               "scalar HS retains the original preview speeds and remains available for transforms");
        const auto typed = SimaiParser::parseForTimeline(
            QStringLiteral("(120){4}<HS*1.5>1,<HS*slide=0.6>2-6[4:2],E"));
        expect(typed.ok && typed.playbackEvents(1.).size() == 2
                   && typed.playbackEvents(1.).at(1).second == 1.5,
               "typed HS enables the full event timeline including preceding global changes");
        const auto stock = SimaiParser::validateSyntax(QStringLiteral("(120){4}A1,B2,D3,E4,C,E"));
        const auto alpha = SimaiParser::validateSyntax(QStringLiteral(
            "(120){4}A1,B2h[8:1],D3,E4,C,<COLOR*touch=44AACC>B2-E4[8:1],E"));
        const auto& notes = alpha.noteMarkers;
        expect(stock.ok && stock.noteMarkers.size() == 5
                   && atRadius(stock.noteMarkers[0].touchPoint, 200)
                   && atRadius(stock.noteMarkers[1].touchPoint, 110)
                   && atRadius(stock.noteMarkers[3].touchPoint, 155), "native Touch centers remain unchanged");
        expect(alpha.ok && notes.size() == 7
                   && atRadius(notes[0].touchPoint, 205) && atRadius(notes[1].touchPoint, 115)
                   && atRadius(notes[2].touchPoint, 205) && atRadius(notes[3].touchPoint, 150)
                   && notes[4].touchPoint == center, "Touch and TouchHold use View centers throughout an Alpha chart");
        for (const auto& note : notes) {
            if (note.type == u"slide" && !note.slideSegmentPoints.isEmpty() && !note.slideSegmentPoints.first().isEmpty())
                expect(QLineF(center + note.slideSegmentPoints.first().first(), notes[1].touchPoint).length() < 1e-5
                           && QLineF(center + note.slideSegmentPoints.last().last(), notes[3].touchPoint).length() < 1e-5,
                       "Touch Slide endpoints coincide with Touch centers");
        }

        const auto shifted = SimaiParser::validateSyntax(QStringLiteral("(120){4}B2~[4.8]f,C,E"));
        PreviewFrameState frame;
        frame.noteMarkers = shifted.noteMarkers;
        frame.render.fireworkStyle = PreviewFireworkStyle::Standard;
        frame.playheadSeconds = .04;
        const QRectF square(0, 0, 540, 540);
        const PreviewActiveMarkerView view(frame.noteMarkers);
        const auto hit = buildPreviewTouchJudgeLayerState(frame, view, square);
        const auto firework = buildPreviewJudgeFireworkLayerState(frame, view, square);
        const auto labels = buildPreviewChartReviewPreparedEvents(frame.noteMarkers, false, false, false, true);
        expect(shifted.ok && frame.noteMarkers.size() == 2 && frame.noteMarkers.front().touchPad == u"B2"
                   && atRadius(frame.noteMarkers.front().touchPoint, 115)
                   && !hit.sprites.isEmpty() && atRadius(hit.sprites.first().center, 240)
                   && firework.active && atRadius(firework.center, 240)
                   && labels.size() == 2 && atRadius(labels[0].placement.logicalCenter, 217)
                   && labels[1].placement.logicalCenter == QPointF(270, 300),
               "radius inheritance moves visible feedback without changing the physical pad");
    }
    return failures ? 1 : 0;
}
