#include "core/zypper_parser.hpp"

#include <QRegularExpression>

#include <algorithm>

namespace rpm_gui {

namespace {

QString matchStatusHint(const QString& text) {
    struct Mapping {
        const char* zhNeedle;
        const char* enNeedle;
        const char* hint;
    };
    static constexpr Mapping kMappings[] = {
        {"正在刷新服务", "refreshing service", "正在刷新软件服务…"},
        {"正在刷新软件源", "refreshing repository", "正在刷新软件源…"},
        {"正在加载软件源", "loading repository", "正在读取软件源元数据…"},
        {"正在读取已安装的软件包", "reading installed", "正在分析本机已安装软件包…"},
        {"正在解决软件包依赖", "resolving package dependencies", "正在解析软件包依赖关系…"},
        {"正在强制安装", "forcing installation", "正在准备软件包事务…"},
        {"正在检索：", "retrieving:", "正在准备安装包文件…"},
    };
    const QString lowered = text.toLower();
    for (const auto& item : kMappings) {
        if (text.contains(QString::fromUtf8(item.zhNeedle)) ||
            lowered.contains(QLatin1String(item.enNeedle))) {
            return QString::fromUtf8(item.hint);
        }
    }
    return {};
}

QString stripTrailingColon(QString label) {
    while (label.endsWith(QLatin1Char(':')) || label.endsWith(QChar(0xFF1A))) {
        label.chop(1);
    }
    return label.trimmed();
}

bool looksLikeSolverProblemMessage(const QString& text) {
    return text.contains(QStringLiteral("问题：")) ||
           text.contains(QStringLiteral("问题:")) ||
           text.contains(QStringLiteral("Problem:")) ||
           text.contains(QStringLiteral("解决方案")) ||
           text.contains(QStringLiteral("Solution "));
}

}  // namespace

QHash<QString, QString> parseProblemSolutions(
    const QString& messageText,
    QString* problemHeaderOut) {
    static const QRegularExpression solutionStartRe(
        QStringLiteral("^\\s*(?:解决方案|Solution)\\s*(\\d+)\\s*[：:]\\s*(.*)$"));
    static const QRegularExpression problemLineRe(
        QStringLiteral("^\\s*(?:问题|Problem)\\s*[：:]"));

    QHash<QString, QString> solutions;
    QStringList problemLines;
    QString currentSolNum;
    QStringList currentSolParts;

    auto flushSolution = [&]() {
        if (!currentSolNum.isEmpty()) {
            solutions.insert(currentSolNum, currentSolParts.join(QLatin1Char(' ')).trimmed());
            currentSolNum.clear();
            currentSolParts.clear();
        }
    };

    const QStringList lines = messageText.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines) {
        const QString trimmed = rawLine.trimmed();
        const QRegularExpressionMatch solMatch = solutionStartRe.match(rawLine);
        if (solMatch.hasMatch()) {
            flushSolution();
            currentSolNum = solMatch.captured(1);
            const QString firstPart = solMatch.captured(2).trimmed();
            if (!firstPart.isEmpty()) {
                currentSolParts.append(firstPart);
            }
            continue;
        }

        if (!currentSolNum.isEmpty()) {
            if (trimmed.isEmpty()) {
                flushSolution();
            } else if (problemLineRe.match(rawLine).hasMatch()) {
                flushSolution();
                problemLines.append(trimmed);
            } else {
                currentSolParts.append(trimmed);
            }
            continue;
        }

        if (!trimmed.isEmpty()) {
            problemLines.append(trimmed);
        }
    }
    flushSolution();

    if (problemHeaderOut != nullptr) {
        *problemHeaderOut = problemLines.join(QLatin1Char('\n')).trimmed();
    }
    return solutions;
}

void ZypperXmlStreamParser::reset() {
    reader_.clear();
    xmlBroken_ = false;
    inMessage_ = false;
    currentMessageType_.clear();
    currentMessageBuf_.clear();
    inInstallSummary_ = false;
    currentSummaryBucket_.clear();
    inPrompt_ = false;
    inPromptText_ = false;
    inPromptDescription_ = false;
    currentPrompt_ = PromptRequest{};
    currentPromptTextBuf_.clear();
    currentPromptDescBuf_.clear();
    pendingProblemMessage_.clear();
    sawNothingToDo_ = false;
    sawInstallProgress_ = false;
    phaseMaxPercent_.clear();
    phaseDone_.clear();
    errorMessages_.clear();
    summaryCounts_ = {
        {QStringLiteral("to-install"), 0},
        {QStringLiteral("to-upgrade"), 0},
        {QStringLiteral("to-reinstall"), 0},
        {QStringLiteral("to-downgrade"), 0},
    };
}

QList<InstallEvent> ZypperXmlStreamParser::feed(const QString& chunk) {
    if (chunk.isEmpty()) {
        return {};
    }
    if (xmlBroken_) {
        return emitPlainLines(chunk);
    }

    reader_.addData(chunk);
    QList<InstallEvent> events = drainTokens();
    if (reader_.hasError() && reader_.error() != QXmlStreamReader::PrematureEndOfDocumentError) {
        xmlBroken_ = true;
        events.append(emitPlainLines(chunk));
    }
    return events;
}

QList<InstallEvent> ZypperXmlStreamParser::close() {
    if (xmlBroken_) {
        return {};
    }
    return drainTokens();
}

int ZypperXmlStreamParser::totalAffectedPackages() const {
    int total = 0;
    for (auto it = summaryCounts_.cbegin(); it != summaryCounts_.cend(); ++it) {
        total += it.value();
    }
    return total;
}

QList<InstallEvent> ZypperXmlStreamParser::emitPlainLines(const QString& text) const {
    QList<InstallEvent> events;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString& line : lines) {
        const QString stripped = line.trimmed();
        if (!stripped.isEmpty()) {
            InstallEvent evt;
            evt.kind = InstallEvent::Kind::Log;
            evt.message = stripped;
            evt.raw = line;
            events.append(evt);
        }
    }
    return events;
}

void ZypperXmlStreamParser::handleProgressStart(
    const QXmlStreamAttributes& attrs,
    QList<InstallEvent>& out) {
    const QString progressId = attrs.value(QLatin1String("id")).toString().trimmed();
    if (progressId == QLatin1String("install-resolvable")) {
        sawInstallProgress_ = true;
    }

    QString label = stripTrailingColon(attrs.value(QLatin1String("name")).toString().trimmed());
    if (label.isEmpty()) {
        label = QStringLiteral("正在处理…");
    }
    const QPair<QString, QString> phaseKey{progressId, label};

    const QString doneAttr = attrs.value(QLatin1String("done")).toString();
    const bool isDone = (doneAttr == QLatin1String("0") || doneAttr == QLatin1String("1"));
    const QString valueStr = attrs.value(QLatin1String("value")).toString();
    bool hasValue = false;
    const int parsedValue = valueStr.toInt(&hasValue);

    if (isDone) {
        phaseMaxPercent_[phaseKey] = 100;
        InstallEvent prog;
        prog.kind = InstallEvent::Kind::Progress;
        prog.message = label;
        prog.percent = 100;
        prog.progressId = progressId;
        prog.done = true;
        out.append(prog);

        if (!phaseDone_.contains(phaseKey)) {
            phaseDone_.insert(phaseKey);
            InstallEvent logEvt;
            logEvt.kind = InstallEvent::Kind::Log;
            logEvt.message = QStringLiteral("✓ %1").arg(label);
            out.append(logEvt);
        }
        return;
    }

    const int prevMax = phaseMaxPercent_.value(phaseKey, -1);
    if (!hasValue) {
        InstallEvent prog;
        prog.kind = InstallEvent::Kind::Progress;
        prog.message = label;
        if (prevMax >= 0) {
            prog.percent = prevMax;
        }
        prog.progressId = progressId;
        prog.done = false;
        out.append(prog);
        return;
    }

    int clamped = std::clamp(parsedValue, 0, 100);
    if (prevMax > 0 && clamped < prevMax) {
        clamped = prevMax;
    } else {
        phaseMaxPercent_[phaseKey] = clamped;
    }

    InstallEvent prog;
    prog.kind = InstallEvent::Kind::Progress;
    prog.message = label;
    prog.percent = clamped;
    prog.progressId = progressId;
    prog.done = false;
    out.append(prog);
}

void ZypperXmlStreamParser::handleMessageEnd(QList<InstallEvent>& out) {
    const QString text = currentMessageBuf_.trimmed();
    currentMessageBuf_.clear();
    inMessage_ = false;
    if (text.isEmpty()) {
        return;
    }

    if (text.contains(QStringLiteral("无事可做")) ||
        text.contains(QStringLiteral("Nothing to do"), Qt::CaseInsensitive)) {
        sawNothingToDo_ = true;
    }

    const QString msgType = currentMessageType_.toLower();
    if (msgType == QLatin1String("error")) {
        errorMessages_.append(text);
        InstallEvent evt;
        evt.kind = InstallEvent::Kind::Error;
        evt.message = text;
        evt.raw = text;
        out.append(evt);
        return;
    }

    if (msgType == QLatin1String("warning")) {
        InstallEvent evt;
        evt.kind = InstallEvent::Kind::Log;
        evt.message = QStringLiteral("[警告] %1").arg(text);
        evt.raw = text;
        out.append(evt);
        return;
    }

    if (looksLikeSolverProblemMessage(text)) {
        if (pendingProblemMessage_.isEmpty()) {
            pendingProblemMessage_ = text;
        } else {
            pendingProblemMessage_.append(QLatin1Char('\n') + text);
        }
    }

    InstallEvent logEvt;
    logEvt.kind = InstallEvent::Kind::Log;
    logEvt.message = text;
    logEvt.raw = text;
    out.append(logEvt);

    const QString hint = matchStatusHint(text);
    if (!hint.isEmpty()) {
        InstallEvent statusEvt;
        statusEvt.kind = InstallEvent::Kind::Status;
        statusEvt.message = hint;
        out.append(statusEvt);
    }
}

void ZypperXmlStreamParser::handlePromptEnd(QList<InstallEvent>& out) {
    inPrompt_ = false;
    inPromptText_ = false;
    inPromptDescription_ = false;
    currentPrompt_.text = currentPromptTextBuf_.trimmed();
    currentPrompt_.description = currentPromptDescBuf_.trimmed();
    currentPromptTextBuf_.clear();
    currentPromptDescBuf_.clear();

    QString problemSource = pendingProblemMessage_;
    if (!currentPrompt_.description.isEmpty()) {
        if (problemSource.isEmpty()) {
            problemSource = currentPrompt_.description;
        } else if (!problemSource.contains(currentPrompt_.description)) {
            problemSource.append(QLatin1Char('\n') + currentPrompt_.description);
        }
    }
    pendingProblemMessage_.clear();

    if (!problemSource.isEmpty() && looksLikeSolverProblemMessage(problemSource)) {
        QString header;
        const QHash<QString, QString> solutions = parseProblemSolutions(problemSource, &header);
        currentPrompt_.problemText = header.isEmpty() ? problemSource : header;
        for (PromptOption& opt : currentPrompt_.options) {
            if (solutions.contains(opt.value)) {
                opt.detailedDesc = solutions.value(opt.value);
            }
        }
        if (!solutions.isEmpty() && looksLikeSolverProblemMessage(currentPrompt_.description)) {
            currentPrompt_.description.clear();
        }
    }

    InstallEvent evt;
    evt.kind = InstallEvent::Kind::Prompt;
    evt.message = currentPrompt_.text;
    evt.prompt = currentPrompt_;
    out.append(evt);
    currentPrompt_ = PromptRequest{};
}

QList<InstallEvent> ZypperXmlStreamParser::drainTokens() {
    QList<InstallEvent> events;

    while (!reader_.atEnd()) {
        const QXmlStreamReader::TokenType token = reader_.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString tag = reader_.name().toString();
            if (tag == QLatin1String("progress")) {
                handleProgressStart(reader_.attributes(), events);
            } else if (tag == QLatin1String("message")) {
                inMessage_ = true;
                currentMessageType_ =
                    reader_.attributes().value(QLatin1String("type")).toString();
                if (currentMessageType_.isEmpty()) {
                    currentMessageType_ = QStringLiteral("info");
                }
                currentMessageBuf_.clear();
            } else if (tag == QLatin1String("install-summary")) {
                inInstallSummary_ = true;
                currentSummaryBucket_.clear();
            } else if (inInstallSummary_ && summaryCounts_.contains(tag)) {
                currentSummaryBucket_ = tag;
            } else if (inInstallSummary_ && !currentSummaryBucket_.isEmpty() &&
                       tag == QLatin1String("solvable")) {
                summaryCounts_[currentSummaryBucket_] = summaryCounts_.value(currentSummaryBucket_) + 1;
            } else if (tag == QLatin1String("prompt")) {
                inPrompt_ = true;
                inPromptText_ = false;
                inPromptDescription_ = false;
                currentPrompt_ = PromptRequest{};
                currentPrompt_.id = reader_.attributes().value(QLatin1String("id")).toString();
                currentPromptTextBuf_.clear();
                currentPromptDescBuf_.clear();
            } else if (inPrompt_ && tag == QLatin1String("text")) {
                inPromptText_ = true;
            } else if (inPrompt_ && tag == QLatin1String("description")) {
                inPromptDescription_ = true;
            } else if (inPrompt_ && tag == QLatin1String("option")) {
                PromptOption opt;
                opt.value = reader_.attributes().value(QLatin1String("value")).toString();
                opt.desc = reader_.attributes().value(QLatin1String("desc")).toString();
                opt.isDefault =
                    (reader_.attributes().value(QLatin1String("default")).toString() ==
                     QLatin1String("1"));
                currentPrompt_.options.append(opt);
            }
        } else if (token == QXmlStreamReader::Characters) {
            if (inMessage_) {
                currentMessageBuf_.append(reader_.text());
            } else if (inPromptText_) {
                currentPromptTextBuf_.append(reader_.text());
            } else if (inPromptDescription_) {
                currentPromptDescBuf_.append(reader_.text());
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QString tag = reader_.name().toString();
            if (tag == QLatin1String("message") && inMessage_) {
                handleMessageEnd(events);
            } else if (inInstallSummary_ && tag == currentSummaryBucket_) {
                currentSummaryBucket_.clear();
            } else if (tag == QLatin1String("install-summary") && inInstallSummary_) {
                inInstallSummary_ = false;
                currentSummaryBucket_.clear();
                const int total = totalAffectedPackages();
                if (total > 0) {
                    const QString msg = QStringLiteral("共需变更 %1 个软件包（含依赖）").arg(total);
                    InstallEvent sumEvt;
                    sumEvt.kind = InstallEvent::Kind::Summary;
                    sumEvt.message = msg;
                    events.append(sumEvt);

                    InstallEvent logEvt;
                    logEvt.kind = InstallEvent::Kind::Log;
                    logEvt.message = msg;
                    events.append(logEvt);
                }
            } else if (inPrompt_ && tag == QLatin1String("text")) {
                inPromptText_ = false;
            } else if (inPrompt_ && tag == QLatin1String("description")) {
                inPromptDescription_ = false;
            } else if (inPrompt_ && tag == QLatin1String("prompt")) {
                handlePromptEnd(events);
            }
        }
    }

    return events;
}

QStringList buildZypperHelperArgs(const InstallOptions& options) {
    QStringList args{QStringLiteral("--backend"), QStringLiteral("zypper")};
    if (options.interactive) {
        args.append(QStringLiteral("--interactive"));
    }
    if (options.allowUnsigned) {
        args.append(QStringLiteral("--allow-unsigned"));
    }
    if (options.allowDowngrade) {
        args.append(QStringLiteral("--allow-downgrade"));
    }
    if (options.forceReinstall) {
        args.append(QStringLiteral("--force"));
    }
    if (options.noRefresh) {
        args.append(QStringLiteral("--no-refresh"));
    }
    args.append(QStringLiteral("--"));
    args.append(options.rpmPaths);
    return args;
}

QString explainExitCode(int exitCode, const QStringList& errorMessages, const QString& rawLogs) {
    if (exitCode == 126) {
        return QStringLiteral("已取消管理员密码授权。");
    }

    QStringList cleaned;
    for (const QString& msg : errorMessages) {
        const QString trimmed = msg.trimmed();
        if (!trimmed.isEmpty()) {
            cleaned.append(trimmed);
        }
    }

    const QString joinedLower =
        (cleaned.join(QLatin1Char('\n')) + QLatin1Char('\n') + rawLogs).toLower();

    if (exitCode == 127) {
        if (joinedLower.contains(QLatin1String("permission denied")) ||
            joinedLower.contains(QLatin1String("error executing"))) {
            return QStringLiteral(
                "pkexec 无法执行提权辅助程序（Permission denied，退出码 127）。"
                "若系统启用了 SELinux，主目录 ~/.local 下的二进制会被拒绝提权；请改用 RPM 包安装到 /usr，并运行 ./scripts/uninstall.sh 清理冲突的用户态副本。");
        }
        return QStringLiteral("管理员权限认证失败或无法启动授权服务（pkexec 返回 127）。");
    }
    if (exitCode == 7) {
        return QStringLiteral(
            "检测到另一个软件包管理器（如 YaST、Discover 或终端 zypper）正在运行，请先关闭后再重试。");
    }

    if (joinedLower.contains(QLatin1String("signature verification failed")) ||
        joinedLower.contains(QLatin1String("no digest")) ||
        joinedLower.contains(QLatin1String("unsigned"))) {
        const QString detail =
            cleaned.isEmpty() ? QStringLiteral("软件包签名校验未通过。") : cleaned.last();
        return QStringLiteral("签名校验被拒绝：%1").arg(detail);
    }

    if (joinedLower.contains(QLatin1String("404")) ||
        joinedLower.contains(QLatin1String("download")) ||
        joinedLower.contains(QLatin1String("metadata")) ||
        joinedLower.contains(QLatin1String("no-refresh")) ||
        joinedLower.contains(QStringLiteral("下载")) ||
        joinedLower.contains(QStringLiteral("元数据"))) {
        const QString detail =
            cleaned.isEmpty() ? QStringLiteral("无法下载远端软件包或元数据已过期。") : cleaned.last();
        return QStringLiteral("%1（若勾选了「跳过刷新软件源」，请取消勾选后重试）").arg(detail);
    }

    if (joinedLower.contains(QLatin1String("nothing provides")) ||
        joinedLower.contains(QLatin1String("dependency")) ||
        joinedLower.contains(QStringLiteral("需要"))) {
        const QString detail =
            cleaned.isEmpty() ? QStringLiteral("存在未满足的依赖关系。") : cleaned.last();
        return QStringLiteral("依赖解析失败：%1").arg(detail);
    }

    if (joinedLower.contains(QLatin1String("conflicts with")) ||
        joinedLower.contains(QLatin1String("file conflict")) ||
        joinedLower.contains(QStringLiteral("冲突"))) {
        const QString detail =
            cleaned.isEmpty() ? QStringLiteral("检测到软件包或文件冲突。") : cleaned.last();
        return QStringLiteral("存在软件包冲突：%1").arg(detail);
    }

    if (!cleaned.isEmpty()) {
        return QStringLiteral("安装失败（退出码 %1）：%2").arg(exitCode).arg(cleaned.last());
    }

    return QStringLiteral("安装过程异常退出（退出码 %1），请展开详细日志查看具体输出。").arg(exitCode);
}

}  // namespace rpm_gui
