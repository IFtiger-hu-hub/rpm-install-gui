#include "core/privilege.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>

namespace rpm_gui {

namespace {

bool isExecutableFile(const QString& path) {
    const QFileInfo info(path);
    return info.exists() && info.isFile() && info.isExecutable();
}

bool isSelinuxEnforcing() {
    QFile enforceFile(QStringLiteral("/sys/fs/selinux/enforce"));
    if (!enforceFile.open(QIODevice::ReadOnly)) {
        return false;
    }
    return enforceFile.read(4).trimmed() == "1";
}

bool promptHasOption(const PromptRequest& prompt, const QString& value) {
    return std::any_of(prompt.options.cbegin(), prompt.options.cend(), [&](const PromptOption& opt) {
        return opt.value == value;
    });
}

}  // namespace

QString resolvePkexecBinary() {
    const QString preferred = QStringLiteral("/usr/bin/pkexec");
    if (isExecutableFile(preferred)) {
        return preferred;
    }
    return QStandardPaths::findExecutable(QStringLiteral("pkexec"));
}

QString resolveHelperPath() {
    const QString systemPath = QStringLiteral("/usr/libexec/rpm-install-gui/rpm-install-gui-helper");
    const QString appDir = QCoreApplication::applicationDirPath();

    // When installed in /usr or running under SELinux enforcing, pkexec blocks executing
    // binaries from ~/.local (gconf_home_t / user_home_t), so prefer the system helper.
    if ((appDir.startsWith(QLatin1String("/usr/")) || isSelinuxEnforcing()) &&
        isExecutableFile(systemPath)) {
        return systemPath;
    }

    if (!appDir.isEmpty()) {
        const QString sibling = QDir(appDir).filePath(QStringLiteral("rpm-install-gui-helper"));
        if (isExecutableFile(sibling)) {
            return sibling;
        }
        const QString relativeLibexec = QDir(appDir).filePath(
            QStringLiteral("../libexec/rpm-install-gui/rpm-install-gui-helper"));
        const QString cleaned = QDir::cleanPath(relativeLibexec);
        if (isExecutableFile(cleaned)) {
            return cleaned;
        }
    }

#ifdef RPM_INSTALL_HELPER_INSTALL_PATH
    const QString compiledPath = QStringLiteral(RPM_INSTALL_HELPER_INSTALL_PATH);
    if (isExecutableFile(compiledPath)) {
        return compiledPath;
    }
#endif

    if (isExecutableFile(systemPath)) {
        return systemPath;
    }
    return {};
}

QStringList buildPkexecCommand(
    const InstallOptions& options,
    const QString& helperOverride,
    const QString& pkexecOverride) {
    const QString pkexecBin = pkexecOverride.isEmpty() ? resolvePkexecBinary() : pkexecOverride;
    const QString helperBin = helperOverride.isEmpty() ? resolveHelperPath() : helperOverride;
    if (pkexecBin.isEmpty() || helperBin.isEmpty()) {
        return {};
    }

    QStringList cmd{pkexecBin, helperBin};
    cmd.append(buildZypperHelperArgs(options));
    return cmd;
}

PrivilegeInstaller::PrivilegeInstaller(QObject* parent) : QObject(parent) {}

void PrivilegeInstaller::start(const InstallOptions& options) {
    options_ = options;
    cancelRequested_ = false;
    userCancelledPrompt_ = false;
    completed_ = false;
    rawXml_.clear();
    readableLines_.clear();
    stderrLines_.clear();
    parser_.reset();
    stdoutDecoder_ = QStringDecoder(QStringDecoder::Utf8);
    stderrDecoder_ = QStringDecoder(QStringDecoder::Utf8);

    const QString pkexecBin = resolvePkexecBinary();
    if (pkexecBin.isEmpty()) {
        InstallResult res;
        res.success = false;
        res.exitCode = 127;
        res.summary = QStringLiteral("无法启动授权程序");
        res.errorReason = QStringLiteral("系统中未找到 pkexec，无法请求管理员权限。");
        emit finished(res);
        return;
    }

    const QString helperBin = resolveHelperPath();
    if (helperBin.isEmpty()) {
        InstallResult res;
        res.success = false;
        res.exitCode = 127;
        res.summary = QStringLiteral("未找到安装辅助程序");
        res.errorReason = QStringLiteral("找不到可执行的 rpm-install-gui-helper，请重新安装本软件。");
        emit finished(res);
        return;
    }

    const QStringList cmd = buildPkexecCommand(options_, helperBin, pkexecBin);
    proc_ = new QProcess(this);
    connect(proc_, &QProcess::readyReadStandardOutput, this, &PrivilegeInstaller::onReadyReadStdout);
    connect(proc_, &QProcess::readyReadStandardError, this, &PrivilegeInstaller::onReadyReadStderr);
    connect(proc_, &QProcess::finished, this, &PrivilegeInstaller::onProcessFinished);
    connect(proc_, &QProcess::errorOccurred, this, &PrivilegeInstaller::onProcessErrorOccurred);

    timer_.start();
    InstallEvent statusEvt;
    statusEvt.kind = InstallEvent::Kind::Status;
    statusEvt.message = QStringLiteral("正在请求管理员授权…");
    emit eventReceived(statusEvt);

    QStringList args = cmd;
    const QString program = args.takeFirst();
    proc_->start(program, args);
}

void PrivilegeInstaller::requestCancel() {
    cancelRequested_ = true;
    if (proc_ != nullptr && proc_->state() != QProcess::NotRunning) {
        proc_->terminate();
    }
}

void PrivilegeInstaller::respondToPrompt(const QString& answer, bool isCancel) {
    if (isCancel) {
        userCancelledPrompt_ = true;
    }

    const QString msg = isCancel
                            ? QStringLiteral("→ 用户取消了操作（输入 %1）").arg(answer)
                            : QStringLiteral("→ 已选择方案：%1").arg(answer);
    readableLines_.append(msg);
    InstallEvent logEvt;
    logEvt.kind = InstallEvent::Kind::Log;
    logEvt.message = msg;
    emit eventReceived(logEvt);

    if (proc_ != nullptr && proc_->state() == QProcess::Running) {
        const QByteArray payload = (answer + QLatin1Char('\n')).toUtf8();
        proc_->write(payload);
    }
}

void PrivilegeInstaller::dispatchEvents(const QList<InstallEvent>& events) {
    for (const InstallEvent& evt : events) {
        if (evt.kind == InstallEvent::Kind::Prompt && evt.prompt.has_value()) {
            const PromptRequest& prompt = *evt.prompt;
            // Automatically confirm the standard summary "Continue? [y/n]" prompt.
            if (prompt.id == QLatin1String("0") && promptHasOption(prompt, QStringLiteral("y"))) {
                if (proc_ != nullptr && proc_->state() == QProcess::Running) {
                    proc_->write("y\n");
                }
                continue;
            }
            emit promptRequested(prompt);
            continue;
        }

        if ((evt.kind == InstallEvent::Kind::Log || evt.kind == InstallEvent::Kind::Error) &&
            !evt.message.isEmpty()) {
            readableLines_.append(evt.message);
        }
        emit eventReceived(evt);
    }
}

void PrivilegeInstaller::onReadyReadStdout() {
    if (proc_ == nullptr) {
        return;
    }
    const QByteArray bytes = proc_->readAllStandardOutput();
    if (bytes.isEmpty()) {
        return;
    }
    const QString chunk = stdoutDecoder_.decode(bytes);
    rawXml_.append(chunk);
    dispatchEvents(parser_.feed(chunk));
}

void PrivilegeInstaller::onReadyReadStderr() {
    if (proc_ == nullptr) {
        return;
    }
    const QByteArray bytes = proc_->readAllStandardError();
    if (bytes.isEmpty()) {
        return;
    }
    const QString text = stderrDecoder_.decode(bytes);
    rawXml_.append(QStringLiteral("[stderr] ") + text);

    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines) {
        const QString stripped = rawLine.trimmed();
        if (stripped.isEmpty()) {
            continue;
        }
        stderrLines_.append(stripped);
        readableLines_.append(stripped);
        InstallEvent evt;
        evt.kind = InstallEvent::Kind::Log;
        evt.message = stripped;
        evt.raw = stripped;
        emit eventReceived(evt);
    }
}

void PrivilegeInstaller::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    if (completed_) {
        return;
    }
    completed_ = true;

    onReadyReadStdout();
    onReadyReadStderr();
    dispatchEvents(parser_.close());

    const double duration = static_cast<double>(timer_.elapsed()) / 1000.0;
    const QString logsText = readableLines_.join(QLatin1Char('\n')).trimmed();

    InstallResult result;
    result.exitCode = exitCode;
    result.logs = logsText;
    result.durationSeconds = duration;
    result.rawXml = rawXml_;

    if (cancelRequested_ || userCancelledPrompt_) {
        result.success = false;
        result.cancelled = true;
        result.summary = QStringLiteral("已取消安装");
        result.errorReason = QStringLiteral("用户主动取消了安装操作。");
        emit finished(result);
        return;
    }

    if (isPkexecDismissed(exitCode, stderrLines_)) {
        result.success = false;
        result.cancelled = true;
        result.summary = QStringLiteral("已取消管理员授权");
        result.errorReason = QStringLiteral("用户取消了管理员密码输入。");
        emit finished(result);
        return;
    }

    if (exitStatus == QProcess::NormalExit && exitCode == 0) {
        if (parser_.totalAffectedPackages() == 0 && parser_.sawNothingToDo() &&
            !parser_.sawInstallProgress()) {
            result.success = true;
            result.cancelled = false;
            result.installedCount = 0;
            result.summary = QStringLiteral("未安装任何软件包（已按所选方案跳过安装，用时 %1 秒）。")
                                 .arg(duration, 0, 'f', 1);
            emit finished(result);
            return;
        }

        const int total =
            parser_.totalAffectedPackages() > 0 ? parser_.totalAffectedPackages()
                                                : options_.rpmPaths.size();
        result.success = true;
        result.cancelled = false;
        result.installedCount = total;
        result.summary = QStringLiteral("安装完成，共处理 %1 个软件包（用时 %2 秒）。")
                             .arg(total)
                             .arg(duration, 0, 'f', 1);
        emit finished(result);
        return;
    }

    result.success = false;
    result.cancelled = false;
    result.summary = QStringLiteral("软件包安装失败");
    QStringList mergedErrors = parser_.errorMessages();
    for (const QString& err : stderrLines_) {
        if (!mergedErrors.contains(err)) {
            mergedErrors.append(err);
        }
    }
    result.errorReason = explainExitCode(exitCode, mergedErrors, logsText.isEmpty() ? rawXml_ : logsText);
    emit finished(result);
}

void PrivilegeInstaller::onProcessErrorOccurred(QProcess::ProcessError error) {
    if (completed_ || error != QProcess::FailedToStart) {
        return;
    }
    completed_ = true;

    InstallResult result;
    result.success = false;
    result.cancelled = false;
    result.exitCode = 1;
    result.summary = QStringLiteral("启动安装进程失败");
    result.errorReason = QStringLiteral("无法启动 pkexec：%1").arg(proc_ ? proc_->errorString() : QString());
    emit finished(result);
}

bool PrivilegeInstaller::isPkexecDismissed(int exitCode, const QStringList& stderrLines) {
    if (exitCode == 126) {
        return true;
    }
    const QString combined = stderrLines.join(QLatin1Char('\n')).toLower();
    return combined.contains(QLatin1String("request dismissed")) ||
           combined.contains(QLatin1String("dismissed by user"));
}

}  // namespace rpm_gui
