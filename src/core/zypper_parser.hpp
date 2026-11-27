#pragma once

#include "core/models.hpp"

#include <QHash>
#include <QList>
#include <QPair>
#include <QSet>
#include <QXmlStreamReader>

namespace rpm_gui {

/// Extract problem statement and numbered solutions from a zypper solver message.
QHash<QString, QString> parseProblemSolutions(
    const QString& messageText,
    QString* problemHeaderOut = nullptr);

/// Incremental QXmlStreamReader state machine for `zypper --xmlout` chunks.
class ZypperXmlStreamParser {
public:
    ZypperXmlStreamParser() = default;

    void reset();
    QList<InstallEvent> feed(const QString& chunk);
    QList<InstallEvent> close();

    QStringList errorMessages() const { return errorMessages_; }
    int totalAffectedPackages() const;
    int summaryCount(const QString& bucket) const { return summaryCounts_.value(bucket, 0); }
    bool sawNothingToDo() const { return sawNothingToDo_; }
    bool sawInstallProgress() const { return sawInstallProgress_; }

private:
    QList<InstallEvent> drainTokens();
    QList<InstallEvent> emitPlainLines(const QString& text) const;
    void handleProgressStart(const QXmlStreamAttributes& attrs, QList<InstallEvent>& out);
    void handleMessageEnd(QList<InstallEvent>& out);
    void handlePromptEnd(QList<InstallEvent>& out);

    QXmlStreamReader reader_;
    bool xmlBroken_ = false;
    bool inMessage_ = false;
    QString currentMessageType_;
    QString currentMessageBuf_;
    bool inInstallSummary_ = false;
    QString currentSummaryBucket_;

    bool inPrompt_ = false;
    bool inPromptText_ = false;
    bool inPromptDescription_ = false;
    PromptRequest currentPrompt_;
    QString currentPromptTextBuf_;
    QString currentPromptDescBuf_;
    QString pendingProblemMessage_;
    bool sawNothingToDo_ = false;
    bool sawInstallProgress_ = false;

    QHash<QPair<QString, QString>, int> phaseMaxPercent_;
    QSet<QPair<QString, QString>> phaseDone_;
    QStringList errorMessages_;
    QHash<QString, int> summaryCounts_{
        {QStringLiteral("to-install"), 0},
        {QStringLiteral("to-upgrade"), 0},
        {QStringLiteral("to-reinstall"), 0},
        {QStringLiteral("to-downgrade"), 0},
    };
};

/// Build helper arguments for the zypper backend.
QStringList buildZypperHelperArgs(const InstallOptions& options);

/// Translate zypper/pkexec exit codes and XML errors into a concise user diagnosis.
QString explainExitCode(int exitCode, const QStringList& errorMessages, const QString& rawLogs = {});

}  // namespace rpm_gui
