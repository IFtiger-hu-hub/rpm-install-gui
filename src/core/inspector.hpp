#pragma once

#include "core/models.hpp"

#include <optional>

namespace rpm_gui {

struct EvrTuple {
    QString epoch;
    QString version;
    QString release;
};

/// Resolve canonical path and verify existence, regular file type, and RPM magic bytes.
QString validateRpmFile(const QString& path, QString* errorOut = nullptr);

/// Compare two RPM (epoch, version, release) tuples following rpmvercmp semantics (-1, 0, 1).
int compareEvr(const EvrTuple& candidate, const EvrTuple& installed);

/// Inspect a local RPM package without root privileges.
std::optional<PackageInfo> inspectRpm(const QString& path, QString* errorOut = nullptr);

}  // namespace rpm_gui
