#include "core/chart/transform/NoteStreamMerge.h"

#include "core/chart/parser/SimaiParser.h"

#include <QCoreApplication>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    using namespace miacode::chart_transform;
    using Failure = StreamMergeFailure;
    int failures = 0;
    const auto expect = [&](bool ok, const QString& detail) {
        if (!ok) {
            ++failures;
            QTextStream(stderr) << detail << Qt::endl;
        }
    };
    const auto merged = [&](QString text, int caret = -1) {
        if (caret < 0) caret = text.indexOf(u'@');
        const auto plan = mergeNoteStream(text, caret, caret);
        expect(plan.failure == Failure::None,
               QStringLiteral("Unexpected merge failure %1 in ").arg(int(plan.failure)) + text);
        return text.replace(plan.start, plan.end - plan.start, plan.text);
    };
    const auto rejected = [&](const QString& text, Failure reason) {
        const int caret = text.indexOf(u'@');
        const auto plan = mergeNoteStream(text, caret, caret);
        expect(plan.failure == reason && plan.text.isEmpty() && plan.start == plan.end,
               "Expected a rejected edit in " + text);
    };

    for (const auto& eol : {QStringLiteral("\n"), QStringLiteral("\r\n")}) {
        const auto prefix = QStringLiteral("(120){4},|| 星🌟") + eol;
        const auto stream = QStringLiteral("@{8}1,2,");
        const auto input = prefix + stream + eol + QStringLiteral("{4}3,");
        const int first = prefix.size(), last = first + stream.size();
        expect(selectionInNoteStream(input, first, first) && selectionInNoteStream(input, last, first)
                   && selectionInNoteStream(input, last, last) && !selectionInNoteStream(input, 0, 0)
                   && !selectionInNoteStream(input, first, input.size()), "Caret and selection boundaries");
        expect(merged(input, first + 4) == prefix + QStringLiteral("{8}1/3,2,"), "UTF-16 offsets and EOL");
        const auto plan = mergeNoteStream(input, last, first);
        if (eol == u"\n") {
            QTextDocument doc(input);
            QTextCursor cursor(&doc);
            cursor.setPosition(plan.start);
            cursor.setPosition(plan.end, QTextCursor::KeepAnchor);
            cursor.insertText(plan.text);
            expect(doc.toPlainText() == prefix + QStringLiteral("{8}1/3,2,"), "Single replacement");
            doc.undo();
            expect(doc.toPlainText() == input, "One undo restores both streams");
        }
    }
    const auto wiki = QStringLiteral("@{4}1h,2h,3h,\n{8}1,2,3,4,5,6,");
    expect(merged(wiki) == u"{8}1h/1,2,2h/3,4,3h/5,6,", "Chapter 2 example");
    const auto layers = QStringLiteral("@{2}1h,2h,\n@{4}3,4,5,6,\n{8}1,2,3,4,5,6,7,8,");
    expect(merged(layers) == u"@{4}3,4,5,6,\n{8}1h/1,2,3,4,2h/5,6,7,8,", "Skip adjacent streams");
    expect(merged(QStringLiteral("{6},\n@{8}1,2,\n3,4,5,E")) == u"{6},\n{24}1/3,,,2,4,,,,{6}5,E",
           "LCM and inherited main subdivision");
    expect(merged(QStringLiteral("@{8}1,2,3,\n{4}4,5,6,")) == u"{8}1/4,2,3/5,,{4}6,",
           "Preserve the remainder of the final main beat");

    const auto rich = QStringLiteral(
        "(120){4}\n@start\n@*{8}<SV*2>1~[skin/a.png],|| comment *@\n"
        "{16}<TEXT*(\"@{8}, *@, ||, >\n二\",8:1)>A1b,|* <SV*9>1, *|3,\n*@\n"
        "@7/8\n@3A587A\n{4}1<5[8:1],\n@end\nE");
    const int at = rich.indexOf(u"@*");
    const int end = rich.lastIndexOf(u"*@") + 2;
    expect(selectionInNoteStream(rich, at, end) && !selectionInNoteStream(rich, end, end),
           "Closing marker and quoted delimiters");
    const auto output = merged(rich, at + 4);
    const auto result = SimaiParser::validateSyntax(output);
    expect(output.contains(u"|| comment *@\n") && output.contains(u"|* <SV*9>1, *|")
               && output.contains(u"@7/8\n@3A587A\n") && output.contains(u"1~[skin/a.png]/1<5[8:1]")
               && output.contains(u"<TEXT*(\"@{8}, *@, ||, >\n二\",8:1)>")
               && result.ok && result.exportStart == 0 && result.exportEnd == .5
               && result.alphaEvents.size() == 2 && result.alphaEvents.last().second == .25
               && result.alphaEvents.last().subtitle.duration == .25,
           "Preserve opaque tokens, editor directives, comments and beat lengths in " + output);
    const auto ignored = QStringLiteral("<TEXT*(\"@* x *@\",1)>,|| @{4}1,\n|* @{4}2, *|");
    expect(!selectionInNoteStream(ignored, 10, 10)
               && !selectionInNoteStream(ignored, ignored.indexOf(u"@{"), ignored.indexOf(u"@{"))
               && !selectionInNoteStream(ignored, ignored.lastIndexOf(u"@{"), ignored.lastIndexOf(u"@{")),
           "Quoted and commented examples do not enable merge");

    expect(merged(QStringLiteral("(120)\n@{4}1,2,\n(240){4}3,4,5,6,E"))
               == u"(120)\n(240){4}1/3,4,2/5,6,E", "Project wall time across a BPM change");
    expect(merged(QStringLiteral("@{4}<SV*2>1`2,\n{4}3`4,E")) == u"{4}<SV*2>1/3`2/4,E",
           "Each notes must use the same stagger offset");
    rejected(QStringLiteral("@{4}1,\n{4}3,4`5,E"), Failure::TimingConflict);
    rejected(QStringLiteral("(120)\n@{4}1h[4:1],\n(240){4}3,4,E"), Failure::TimingConflict);
    rejected(QStringLiteral("@{4}1,2,\n{4}3,E"), Failure::ShortMainStream);
    rejected(QStringLiteral("@{4}1<SV*2>,\n{4}3,E"), Failure::InvalidSource);
    rejected(QStringLiteral("@{64}1,\n{63}3,E"), Failure::GridLimit);
    rejected(QStringLiteral("@{3072}1,{1}") + QString(70, u',') + QStringLiteral("\n{1}") + QString(71, u','),
             Failure::TooManySlots);
    return failures == 0 ? 0 : 1;
}
