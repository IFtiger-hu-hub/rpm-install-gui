#pragma once

#include "core/models.hpp"

#include <QList>
#include <QWidget>

namespace rpm_gui {

/// Ask user to explicitly confirm ignoring missing/unverified RPM signatures.
bool confirmUnsignedInstall(QWidget* parent, const QList<PackageInfo>& packages);

}  // namespace rpm_gui
