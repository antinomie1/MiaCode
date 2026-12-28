#include "core/chart/alpha/AlphaSyntax.h"
#include "editor/AlphaEffectEdit.h"

#include <QDebug>

using namespace miacode;

int main()
{
    int failures = 0;
    const auto expect = [&](bool ok, const QString& what) {
        if (!ok) {
            qCritical().noquote() << "FAIL" << what;
            ++failures;
        }
    };

    for (const auto& raw : alpha::completions()) {
        const auto name = raw.section(u'*', 0, 0);
        const auto text = editor::effectTemplate(name);
        expect(alpha::parseCommand(text, 0., 120.).error.isEmpty(), name + " preset");
        const auto fields = editor::effectFields(text);
        expect(!fields.isEmpty(), name + " controls");
        for (const auto& field : fields) {
            const auto value = field.value(text);
            const auto replacement = field.encode(value, text);
            expect(field.start >= 0 && field.length >= 0 && field.start + field.length <= text.size()
                       && replacement == text.mid(field.start, field.length), name + " " + field.label);
        }
    }

    const QString source = QStringLiteral("(120){4}1,\n<TEXT*(\"弦,>🌠\n二\",2)><SIZE*1.2>3,4,");
    const int end = source.indexOf(u">3,");
    const auto site = editor::effectSiteAt(source, source.indexOf(u'二'));
    expect(site.valid() && source.mid(site.start, site.length) == u"<TEXT*(\"弦,>🌠\n二\",2)>"
               && site.second == .5, "quoted delimiter, Unicode and newline do not split the command");
    const auto current = editor::effectSiteAt(source, end);
    expect(source.mid(current.start, current.length) == u"<SIZE*1.2>", "closing bracket");
    const auto insertion = editor::effectSiteAt(source, end + 1);
    expect(insertion.start == end + 1 && insertion.length == 0, "insert after existing controls");
    auto edit = current.replace(QStringLiteral("<SV*2>")).transaction;
    auto result = source;
    result.replace(edit.replacementStart, edit.replacementEnd - edit.replacementStart, edit.replacementText);
    expect(result.endsWith(u"<SV*2>3,4,") && result.at(edit.position) == u'3', "single undoable span");

    const QString nested = QStringLiteral("(120){4}1,@*{8}2,<COLOR*112233>3,*@4,");
    const auto stream = editor::effectSiteAt(nested, nested.indexOf(u"COLOR"));
    expect(stream.second == .75 && nested.mid(stream.start, stream.length) == u"<COLOR*112233>",
           "stream uses its own clock");

    const auto change = [&](QString text, const QString& label, const QString& value) {
        for (const auto& field : editor::effectFields(text)) {
            if (field.label == label)
                return text.replace(field.start, field.length, field.encode(value, text));
        }
        return QString();
    };
    expect(change("<SV*1.5>", "target", "tap") == u"<SV*tap=1.5>", "apply to a single type");
    expect(change("<COLOR*hold=FFBB00>", "progression", "ramp") == u"<COLOR*hold=(FFFFFF,FFBB00,4:1,linear)>",
           "convert to gradient");
    expect(change("<SIZE*tap=((1,2),(2,3),4:1,sinein),hold=(1,1)>", "progression", "constant")
               == u"<SIZE*tap=(2,3),hold=(1,1)>", "nested dimensions and other targets");
    expect(change("<JLINE*(11223350,4:1)>", "color", "#dd0011") == u"<JLINE*(DD001150,4:1)>", "keep alpha");
    expect(change(QStringLiteral("<TEXT*(\"a,=\",x=0,2)>"), "caption", QStringLiteral("a,\"b\""))
               == u"<TEXT*(\"a,\\\"b\\\"\",x=0,2)>", "escape captions");
    expect(change("<HS*(2)>", "factor", "1.8") == u"<HS*(1.8)>", "preserve single parentheses");
    expect(change("<SPAWNMODE*NULL>", "value", "Once") == u"<SPAWNMODE*Once>", "edit reset spawn mode");
    expect(change("<TINT*(1,2,1,0.4,112233)>", "color", "#11AA55") == u"<TINT*(1,2,1,0.4,11AA55)>",
           "legacy filter envelope");
    expect(change("<TEXT*(\"a\",2,,,,\"font=1.ttf\")>", "font", "b.ttf")
               == u"<TEXT*(\"a\",2,,,,\"b.ttf\")>", "positional filename");
    expect(editor::effectFields(QString()).isEmpty()
               && editor::effectFields("<SV*(1,>").isEmpty(), "incomplete command");
    return failures ? 1 : 0;
}
