#pragma once

#include <QString>

namespace rpm_gui {

inline constexpr const char* kDesktopId = "rpm-install-gui.desktop";

/// Return true when `rpm-install-gui.desktop` is the default handler for `.rpm`.
bool isDefaultRpmHandler();

/// Register `rpm-install-gui.desktop` as the default double-click handler.
bool setAsDefaultRpmHandler(QString* messageOut = nullptr);

}  // namespace rpm_gui
