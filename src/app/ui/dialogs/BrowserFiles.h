#pragma once

#include <QObject>
#include <QJSValue>
#include <QStringList>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

namespace miacode::ui {

// Use the browser's real file picker while the original QML UI and document
// APIs keep using local URLs. Browser filesystem paths are session-local.
class BrowserFiles final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;

    Q_INVOKABLE void pick(bool folder, bool multiple,
                          const QStringList& filters, QJSValue callback);
    Q_INVOKABLE QUrl saveTarget(const QUrl& suggested);
};

} // namespace miacode::ui
