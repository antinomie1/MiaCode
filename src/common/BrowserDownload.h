#pragma once
#include <QString>
#ifdef Q_OS_WASM
namespace miacode::browser {
bool downloadSavedChart(const QString& path);
}
#endif
