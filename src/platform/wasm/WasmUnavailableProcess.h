// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QIODevice>
#include <QStringList>
#include <QTimer>
#include <QProcessEnvironment>

// The browser cannot start native processes. Preserve the existing API's
// FailedToStart path; never report successful execution or write output.
class WasmUnavailableProcess : public QIODevice {
    Q_OBJECT
public:
    enum ProcessState { NotRunning, Starting, Running };
    enum ProcessError { FailedToStart, Crashed, Timedout, ReadError, WriteError, UnknownError };
    enum ExitStatus { NormalExit, CrashExit };
    enum ProcessChannel { StandardOutput, StandardError };
    enum ProcessChannelMode { SeparateChannels, MergedChannels, ForwardedChannels, ForwardedOutputChannel, ForwardedErrorChannel };
    Q_ENUM(ProcessState)
    Q_ENUM(ProcessError)
    Q_ENUM(ExitStatus)
    explicit WasmUnavailableProcess(QObject* parent=nullptr) : QIODevice(parent) { setErrorString(QStringLiteral("Native subprocesses are unavailable in the browser")); }
    static QString nullDevice() { return QStringLiteral("/dev/null"); }
    ProcessState state() const { return NotRunning; }
    ProcessError error() const { return FailedToStart; }
    ExitStatus exitStatus() const { return CrashExit; }
    int exitCode() const { return -1; }
    qint64 processId() const { return 0; }
    void setProcessChannelMode(ProcessChannelMode) {}
    void setReadChannel(ProcessChannel) {}
    void setStandardOutputFile(const QString&,QIODeviceBase::OpenMode=QIODeviceBase::Truncate) {}
    void setProcessEnvironment(const QProcessEnvironment&) {}
    void start(const QString&,const QStringList& args = {},QIODeviceBase::OpenMode=QIODeviceBase::ReadWrite) {
        QTimer::singleShot(0,this,[this]{emit errorOccurred(FailedToStart);});
    }
    bool waitForStarted(int=30000) { return false; }
    bool waitForFinished(int=30000) { return false; }
    bool waitForBytesWritten(int=30000) override { return false; }
    bool waitForReadyRead(int=30000) override { return false; }
    void closeWriteChannel() {}
    void kill() {}
    void terminate() {}
    QByteArray readAllStandardOutput() { return {}; }
    QByteArray readAllStandardError() { return {}; }
signals:
    void readyReadStandardOutput();
    void readyReadStandardError();
    void errorOccurred(WasmUnavailableProcess::ProcessError);
    void finished(int,WasmUnavailableProcess::ExitStatus);
protected:
    qint64 readData(char*,qint64) override { return -1; }
    qint64 writeData(const char*,qint64) override { return -1; }
};
