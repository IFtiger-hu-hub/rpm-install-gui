#pragma once

#include "core/models.hpp"

#include <QList>
#include <QWidget>

namespace rpm_gui {

struct PromptDecision {
    bool cancelled = true;
    QString value;
};

/// Ask user to explicitly confirm ignoring missing/unverified RPM signatures.
bool confirmUnsignedInstall(QWidget* parent, const QList<PackageInfo>& packages);

/// Present an interactive zypper solver or confirmation prompt to the user.
PromptDecision askZypperPrompt(QWidget* parent, const PromptRequest& prompt);

}  // namespace rpm_gui
