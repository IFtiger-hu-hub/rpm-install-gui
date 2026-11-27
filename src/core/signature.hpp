#pragma once

#include "core/models.hpp"

namespace rpm_gui {

/// Pure parser for `LC_ALL=C rpm -K -v` output.
SignatureReport parseChecksigOutput(const QString& output, int returnCode);

/// Run `rpm -K -v -- <path>` without root privileges.
SignatureReport checkRpmSignature(const QString& path);

}  // namespace rpm_gui
