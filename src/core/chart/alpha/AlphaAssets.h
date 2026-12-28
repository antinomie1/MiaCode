#pragma once

#include <QDir>
#include <QMap>
#include <QString>

class SimaiDocument;

namespace miacode::alpha {

// Original relative name -> readable local file below the song directory.
QMap<QString, QString> projectAssets(const SimaiDocument& document, const QDir& source);

}  // namespace miacode::alpha
