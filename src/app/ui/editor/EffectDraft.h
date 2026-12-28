#pragma once

#include "app/ui/editor/ScintillaEditorBridge.h"
#include "app/ui/preview/PreviewModel.h"
#include "editor/AlphaEffectEdit.h"
#include "preview/runtime/PreviewRuntime.h"

#include <QFutureWatcher>
#include <QPointer>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

namespace miacode::ui {

// The editor owns one draft. Neither the workspace, the undo stack nor the
// transport sees the edited text until the user explicitly applies it.
class EffectDraft : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(EffectDraft)
    Q_PROPERTY(bool editing READ editing NOTIFY siteChanged)
    Q_PROPERTY(bool available READ available NOTIFY siteChanged)
    Q_PROPERTY(double second READ second NOTIFY siteChanged)
    Q_PROPERTY(QString command READ command NOTIFY commandChanged)
    Q_PROPERTY(QString name READ name NOTIFY commandChanged)
    Q_PROPERTY(QString error READ error NOTIFY commandChanged)
    Q_PROPERTY(QVariantList fields READ fields NOTIFY fieldsChanged)
    Q_PROPERTY(QStringList values READ values NOTIFY commandChanged)
    Q_PROPERTY(QStringList names READ names CONSTANT)
    Q_PROPERTY(double offset READ offset WRITE setOffset NOTIFY offsetChanged)
public:
    explicit EffectDraft(QObject* parent = nullptr);
    ~EffectDraft() override;

    bool editing() const { return site_.length > 0; }
    bool available() const { return active_ && site_.valid(); }
    double second() const { return site_.second + first_; }
    double offset() const { return offset_; }
    void setOffset(double value);
    QString command() const { return command_; }
    QString name() const;
    QString error() const { return error_; }
    QVariantList fields() const;
    QStringList values() const;
    QStringList names() const;

    Q_INVOKABLE void begin(ScintillaEditorBridge* editor, QObject* preview);
    Q_INVOKABLE void choose(const QString& name);
    Q_INVOKABLE void setCommand(const QString& command);
    Q_INVOKABLE void setValue(int index, const QString& value);
    Q_INVOKABLE bool apply();
    Q_INVOKABLE void cancel();

signals:
    void siteChanged();
    void fieldsChanged();
    void commandChanged();
    void offsetChanged();
    void invalidated();

private:
    using Picture = std::shared_ptr<const PreviewRuntime::EffectPreview>;
    bool current() const;
    void validate(bool rebuild);
    void render();
    void close(bool restore);

    QPointer<ScintillaEditorBridge> editor_;
    QPointer<PreviewModel> preview_;
    QPointer<PreviewRuntime> runtime_;
    QPointer<DocumentModel> document_;
    QString text_;
    QString command_;
    QString error_;
    QVector<editor::EffectField> fields_;
    editor::EffectSite site_;
    double first_ = 0;
    double offset_ = 0;
    double savedPosition_ = 0;
    int difficulty_ = -1;
    quint64 generation_ = 0;
    quint64 revision_ = 0;
    quint64 change_ = 0;
    quint64 running_ = 0;
    bool active_ = false;
    bool resume_ = false;
    QTimer coalesce_;
    QFutureWatcher<Picture> watcher_;
};

}  // namespace miacode::ui
