#pragma once

#include "core/models.hpp"

#include <QList>

#include <optional>

namespace rpm_gui {

/// Parse a `.desktop` file and return DesktopAppEntry if user-launchable.
std::optional<DesktopAppEntry> parseDesktopFile(const QString& desktopPath);

/// Scan `/usr/share/applications/*.desktop` entries belonging to installed packages.
QList<DesktopAppEntry> findLaunchableApps(
    const QList<PackageInfo>& packages,
    const QString& applicationsDirOverride = {});

/// Launch a desktop entry asynchronously via KDE kioclient or gtk-launch.
bool launchDesktopApp(const DesktopAppEntry& entry);

}  // namespace rpm_gui
