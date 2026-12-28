#include "editor/PlaybackFillTimeline.h"

#include "core/chart/model/TimelineMarkerOffset.h"
#include "core/chart/parser/SimaiParser.h"

#include <QDebug>

#include <cmath>
#include <utility>

using namespace miacode::editor;

namespace {

int failures = 0;

void expect(bool result, const char* reason)
{
    if (!result) {
        ++failures;
        qCritical() << reason;
    }
}

bool near(double actual, double expected)
{
    return std::abs(actual - expected) < 1e-7;
}

struct Chart {
    explicit Chart(QString notes, double first = 0)
        : text(QStringLiteral("(120){4}") + notes)
        , timeline(text, miacode::timeline::offset::shiftedNoteMarkers(
              SimaiParser::parseForTimeline(text).noteMarkers, first,
              miacode::timeline::offset::NonFiniteHandling::PassThrough))
    {
    }

    QString rangesAt(double second)
    {
        timeline.activeAt(second, active);
        QStringList ranges;
        for (int i : std::as_const(active)) {
            const auto& span = timeline.span(i);
            ranges.append(text.mid(span.begin, span.headEnd - span.begin) + u'|'
                          + text.mid(span.headEnd, span.end - span.headEnd));
        }
        return ranges.join(u' ');
    }

    const PlaybackFillSpan& span(int index = 0) const { return timeline.span(active.at(index)); }
    QString text;
    PlaybackFillTimeline timeline;
    QVector<int> active;
};

}  // namespace

int main()
{
    using Color = PlaybackFillColor;
    Chart timed(QStringLiteral("1-5[4:1]/3h[1:1],,,,,,,,8,E"), .25);
    expect(timed.rangesAt(.249).isEmpty(), "first offset applied once");
    expect(timed.rangesAt(1.) == u"1|-5[4:1] |3h[1:1]"
           && near(timed.span().progress(1.), .5) && near(timed.span(1).progress(1.), .375)
           && timed.span().headColor == Color::Each && timed.span().bodyColor == Color::Slide,
           "independent each head, moving star and hold");
    expect(timed.rangesAt(1.53) == u"1|-5[4:1] |3h[1:1]" && near(timed.span().opacity(1.53), .5),
           "completed slide fades independently");
    expect(timed.rangesAt(1.75) == u"|3h[1:1]" && timed.rangesAt(2.75).isEmpty(), "exact fade boundaries");
    expect(timed.rangesAt(4.31) == u"8|" && near(timed.span().opacity(4.31), 1)
           && near(timed.span().opacity(4.53), .5) && timed.rangesAt(4.75).isEmpty(), "tap flash and fade");
    expect(timed.rangesAt(.65) == u"1|-5[4:1] |3h[1:1]"
           && near(timed.span().progress(.65), 0) && near(timed.span(1).progress(.65), .2),
           "backwards seek into slide wait");

    Chart groups(QStringLiteral("13,1b-5[4:1]*>3[8:1],,,1?-5[4:1],,,1!-5[4:1],E"));
    expect(groups.rangesAt(.1) == u"1| 3|" && groups.span().headColor == Color::Each, "compact keys");
    expect(groups.rangesAt(1.125) == u"1b|-5[4:1] |>3[8:1]"
           && groups.span().headColor == Color::Break && groups.span().bodyColor == Color::Each
           && near(groups.span().progress(1.125), .25) && near(groups.span(1).progress(1.125), .5),
           "one head and two independently timed branches");
    expect(groups.rangesAt(2.) == u"|1?-5[4:1]" && groups.rangesAt(3.5) == u"|1!-5[4:1]",
           "a missing head contributes no flash");
    // The existing parser apportions the 1.25 s chain by path length.
    // These equal paths meet at 0.5 + 0.625, even with different brackets.
    Chart joints(QStringLiteral("1-3[8:1]-5[2:1],E"));
    expect(joints.rangesAt(1.25) == u"1|-3[8:1] |-5[2:1]"
           && near(joints.span().progress(1.25), 1) && near(joints.span(1).progress(1.25), .2)
           && near(joints.span().opacity(1.45), 1), "timed joints share the final fade");

    Chart shared(QStringLiteral("1-3-5[2:1]~[img/skin.png],,,,1-3[8:1]m-5[2:1],E"));
    expect(shared.rangesAt(1.) == u"1|-3-5[2:1]~[img/skin.png]" && near(shared.span().progress(1.), .5),
           "a skin after a shared duration does not create a false joint");
    expect(shared.rangesAt(3.25) == u"1|-3[8:1]m |-5[2:1]" && near(shared.span(1).progress(3.25), .2),
           "a mine flag belongs to the segment it follows");

    Chart types(QStringLiteral("B1CKE5[4:1],,,A1b-A3[4:1],,,1m-5b[4:1],,,2-6m[4:1],E"));
    expect(types.rangesAt(0) == u"B1|CKE5[4:1]" && types.span().headColor == Color::Touch
           && types.span().bodyColor == Color::Slide, "a projected Touch head appears once");
    expect(types.rangesAt(1.5) == u"A1b|-A3[4:1]" && types.span().headColor == Color::Break, "Break Touch head");
    expect(types.rangesAt(3.) == u"1m|-5b[4:1]" && types.span().headColor == Color::Mine
           && types.span().bodyColor == Color::Break, "mine and break on different parts");
    expect(types.rangesAt(4.5) == u"2|-6m[4:1]" && types.span().bodyColor == Color::Mine, "mine trail");

    Chart decorated(QStringLiteral("1~[img/tap.png]/C,XD1[4:1],,1~[5-7[8:1]],,2$$,E"));
    expect(decorated.rangesAt(0) == u"1~[img/tap.png]| C|", "skin path slash stays in the same note");
    expect(decorated.rangesAt(.6) == u"|XD1[4:1]" && decorated.span().bodyColor == Color::Touch, "noise duration");
    expect(decorated.rangesAt(1.625) == u"|1~[5-7[8:1]]" && near(decorated.span().progress(1.625), .5),
           "borrowed path spans the entire note");
    expect(decorated.rangesAt(2.5) == u"2$$|", "rotating star tap is instantaneous");

    Chart streams(QStringLiteral("|| 1/2,\n<TEXT*(\"示例💫\",2)>1, @*{8}B1,<SV*2>B4/C,*@2,\n@{4}4,5,\n6,E"));
    expect(streams.rangesAt(.1) == u"1|", "UTF-16 positions skip comments and caption payloads");
    expect(streams.rangesAt(.5) == u"B1| 2|" && streams.rangesAt(.75) == u"B1| 2| B4| C|",
           "block stream and main stem are visited together");
    expect(streams.rangesAt(1.35) == u"4| 6|", "line stream rewinds independently of the main stem");
    expect(streams.rangesAt(.5) == u"B1| 2|", "seek returns identical source pieces");
    Chart tick(QStringLiteral("<SV*1>3`4,5,E"));
    expect(tick.rangesAt(.01) == u"3|" && tick.rangesAt(.02) == u"3| 4|", "staggered keys keep distinct starts");
    return failures ? 1 : 0;
}
