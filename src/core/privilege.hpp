#pragma once

#include "core/models.hpp"
#include "core/zypper_parser.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QStringDecoder>

namespace rpm_gui {

/// Locate the pkexec executable (/usr/bin/pkexec or PATH).
QString resolvePkexecBinary();

/// Locate the controlled C++ helper binary in dev, user-local, or system libexec paths.
QString resolveHelperPath();

/// Construct the shell-free pkexec argv list: [pkexec, helperPath, ...args].
QStringList buildPkexecCommand(
    const InstallOptions& options,
    const QString& helperOverride = {},
    const QString& pkexecOverride = {});

/// Asynchronous Qt runner invoking `pkexec rpm-install-gui-helper` and streaming events.
class PrivilegeInstaller : public QObject {
    Q_OBJECT

public:
    explicit PrivilegeInstaller(QObject* parent = nullptr);

    void start(const InstallOptions& options);
    void requestCancel();
    void respondToPrompt(const QString& answer, bool isCancel = false);

signals:
    void eventReceived(const rpm_gui::InstallEvent& event);
    void promptRequested(const rpm_gui::PromptRequest& prompt);
    void finished(const rpm_gui::InstallResult& result);

private slots:
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessErrorOccurred(QProcess::ProcessError error);

private:
    void dispatchEvents(const QList<InstallEvent>& events);
    static bool isPkexecDismissed(int exitCode, const QStringList& stderrLines);

    QProcess* proc_ = nullptr;
    QElapsedTimer timer_;
    ZypperXmlStreamParser parser_;
    InstallOptions options_;
    QStringDecoder stdoutDecoder_{QStringDecoder::Utf8};
    QStringDecoder stderrDecoder_{QStringDecoder::Utf8};
    QString rawXml_;
    QStringList readableLines_;
    QStringList stderrLines_;
    bool cancelRequested_ = false;
    bool userCancelledPrompt_ = false;
    bool completed_ = false;
};

}  // namespace rpm_gui
