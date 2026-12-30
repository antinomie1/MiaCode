#include "BrowserFiles.h"
#include "NativeFolderPicker.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJSEngine>
#include <QPointer>
#include <QRegularExpression>
#include <QUuid>
#include <QtGlobal>

#ifdef Q_OS_WASM
#include <emscripten.h>
#include <functional>
#include <utility>

namespace {
using Completion = std::function<void(const QList<QUrl>&, const QString&)>;
QHash<int, Completion> completions;
int nextRequest = 0;

// The browser provides only files explicitly selected by the user. Copy into
// a unique MEMFS directory, retaining hierarchy for chart-library imports.
EM_JS(void, browserPick, (int id, int folder, int multiple, const char *acceptPtr,
                          const char *directoryPtr), {
    const dir = UTF8ToString(directoryPtr);
    const accept = UTF8ToString(acceptPtr);
    const input = document.createElement('input');
    input.type = 'file';
    input.multiple = !!multiple || !!folder;
    if (folder) input.setAttribute('webkitdirectory', '');
    else if (accept) input.accept = accept;
    input.style.display = 'none';
    let done = false;
    function finish(paths, error) {
        if (done) return;
        done = true;
        input.remove();
        const text = JSON.stringify({paths, error});
        const size = lengthBytesUTF8(text) + 1;
        const ptr = _malloc(size);
        try {
            stringToUTF8(text, ptr, size);
            _miacodeBrowserPickComplete(id, ptr);
        } finally {
            _free(ptr);
        }
    }
    input.addEventListener('cancel', () => finish([], ''));
    input.addEventListener('change', async () => {
        try {
            const paths = new Set();
            FS.mkdirTree(dir);
            for (const file of Array.from(input.files || [])) {
                const relative = folder ? file.webkitRelativePath : file.name;
                const pieces = relative.split('/');
                // Never honor a path that escapes the isolated import root.
                if (!pieces.length || pieces.some(p => !p || p === '.' || p === '..' || p.includes(String.fromCharCode(92))))
                    throw new Error('Invalid file path');
                const path = dir + '/' + pieces.join('/');
                FS.mkdirTree(path.substring(0, path.lastIndexOf('/')));
                FS.writeFile(path, new Uint8Array(await file.arrayBuffer()));
                paths.add(folder ? dir + '/' + pieces[0] : path);
            }
            finish([...paths], '');
        } catch (e) {
            finish([], String(e));
        }
    });
    document.body.append(input);
    try { input.click(); } catch(e) { finish([], String(e)); }
});

void pickFiles(bool folder, bool multiple, const QStringList& filters, Completion callback)
{
    const int id = ++nextRequest;
    completions.insert(id, std::move(callback));
    QStringList accept;
    static const QRegularExpression ext(QStringLiteral(R"(\*\.[A-Za-z0-9]+)"));
    for (const QString& filter : filters) {
        if (filter.contains(QStringLiteral("(*)")) || filter.contains(QStringLiteral("*.*"))) {
            accept.clear();
            break;
        }
        auto it = ext.globalMatch(filter);
        while (it.hasNext()) accept.append(it.next().captured().mid(1));
    }
    const QString root = QStringLiteral("/browser-imports/") +
                         QUuid::createUuid().toString(QUuid::WithoutBraces);
    browserPick(id, folder, multiple, accept.join(',').toUtf8().constData(),
                root.toUtf8().constData());
}
} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void miacodeBrowserPickComplete(int id, const char* json)
{
    auto callback = completions.take(id);
    if (!callback) return;
    const QJsonObject response = QJsonDocument::fromJson(QByteArray(json)).object();
    QList<QUrl> urls;
    for (const QJsonValue& path : response.value(QStringLiteral("paths")).toArray())
        urls.append(QUrl::fromLocalFile(path.toString()));
    callback(urls, response.value(QStringLiteral("error")).toString());
}
#endif

namespace miacode::ui {

void BrowserFiles::pick(bool folder, bool multiple, const QStringList& filters, QJSValue callback)
{
#ifdef Q_OS_WASM
    pickFiles(folder, multiple, filters,
        [guard = QPointer<BrowserFiles>(this), callback = std::move(callback)]
        (const QList<QUrl>& urls, const QString& error) mutable {
            if (!guard) return;
            QJSEngine* engine = qjsEngine(guard);
            if (!engine || !callback.isCallable()) return;
            QJSValue result = engine->newArray(static_cast<uint>(urls.size()));
            for (qsizetype i = 0; i < urls.size(); ++i)
                result.setProperty(static_cast<quint32>(i), engine->toScriptValue(urls[i]));
            callback.call({result, QJSValue(error)});
        });
#else
    Q_UNUSED(folder); Q_UNUSED(multiple); Q_UNUSED(filters);
    if (callback.isCallable()) callback.call();
#endif
}

QUrl BrowserFiles::saveTarget(const QUrl& suggested)
{
#ifdef Q_OS_WASM
    QString name = QFileInfo(suggested.toLocalFile()).fileName();
    if (name.isEmpty() || name == "." || name == "..") name = QStringLiteral("maidata.txt");
    QString directory = QStringLiteral("/browser-exports/") +
                        QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!QDir().mkpath(directory)) return {};
    return QUrl::fromLocalFile(directory + '/' + name);
#else
    return suggested;
#endif
}

#ifdef Q_OS_WASM
void showNativeFolders(QObject* lifetime, QObject*, const QString&, const QUrl&,
                       UiRequestService::NativeFolderResult onResolved)
{
    pickFiles(true, true, {}, [guard = QPointer<QObject>(lifetime),
              callback = std::move(onResolved)](const QList<QUrl>& urls, const QString& error) {
        if (guard) callback(urls, error);
    });
}
#endif
} // namespace miacode::ui
