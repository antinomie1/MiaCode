#include "core/scene/AlphaFilterTimeline.h"
#include "core/scene/AlphaVisual.h"
#include "core/scene/PreviewFrameState.h"
#include "core/analysis/MuriAnalyzer.h"
#include "core/chart/alpha/AlphaNotes.h"
#include "core/chart/parser/SimaiParser.h"
#include "core/chart/transform/ChartBatchTransform.h"
#include "core/chart/transform/ChartNormalization.h"
#include "core/scene/PreviewProgressStatsCache.h"
#include "core/scene/PreviewSfxTimeline.h"

#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    int failures = 0;
    const auto expect = [&](bool ok, const QString& description) {
        if (ok) return;
        QTextStream(stderr) << description << Qt::endl;
        ++failures;
    };

    using namespace miacode::preview_sfx_timeline;
    using namespace miacode::chart_transform;
    miacode::preview::scene::PreviewProgressStatsCache stats;
    QVector<Event> sfx;
    QVector<TouchholdSpan> holds;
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

    return failures ? 1 : 0;
}
