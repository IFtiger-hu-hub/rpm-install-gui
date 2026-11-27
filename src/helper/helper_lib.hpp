#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace rpm_helper {

inline constexpr std::array<std::uint8_t, 4> kRpmMagic = {0xED, 0xAB, 0xEE, 0xDB};

struct HelperArgs {
    std::string backend = "zypper";
    bool allow_unsigned = false;
    bool allow_downgrade = false;
    bool force = false;
    bool no_refresh = false;
    bool interactive = false;
    std::vector<std::string> files;
};

class HelperValidationError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Parse CLI arguments using a strict whitelist. Throws HelperValidationError on bad flags.
HelperArgs parseHelperArgs(const std::vector<std::string>& argv);

/// Canonicalize and verify every target RPM path (regular file, `.rpm` suffix, RPM magic).
std::vector<std::string> validateTargetPaths(const std::vector<std::string>& raw_paths);

/// Locate trusted zypper executable (/usr/bin/zypper first, then PATH).
std::string resolveZypperBinary();

/// Build the fixed, shell-free zypper command vector.
std::vector<std::string> buildZypperCommand(
    const std::vector<std::string>& validated_paths,
    const HelperArgs& args,
    const std::string& zypper_bin_override = "");

}  // namespace rpm_helper
