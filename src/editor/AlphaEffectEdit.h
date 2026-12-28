#pragma once

#include "editor/SimaiTextEditPolicy.h"

#include <QString>
#include <QVector>

namespace miacode::editor {

struct EffectSite {
    int start = -1;
    int length = 0;
    double second = 0;
    bool valid() const { return start >= 0; }
    SimaiTextEditResult replace(const QString& command) const;
};

// Spans refer to the original UTF-16 text. Only the chosen argument is
// replaced; whitespace, filename quoting and other assignments survive.
struct EffectField {
    int start = 0;
    int length = 0;
    QString label;
    QString target;
    QString control;
    QStringList choices;
    double minimum = 0;
    double maximum = 1;
    double step = .01;
    bool quoted = false;

    QString value(const QString& command) const;
    QString encode(QString value, const QString& command) const;
};

EffectSite effectSiteAt(const QString& source, int cursor);
QVector<EffectField> effectFields(const QString& command);
QString effectTemplate(const QString& name);

}  // namespace miacode::editor
