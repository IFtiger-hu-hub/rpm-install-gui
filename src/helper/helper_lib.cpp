#include "helper/helper_lib.hpp"

#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace fs = std::filesystem;

namespace rpm_helper {

namespace {

bool endsWithRpmInsensitive(const std::string& path) {
    if (path.size() < 4) {
        return false;
    }
    const std::string tail = path.substr(path.size() - 4);
    return std::tolower(static_cast<unsigned char>(tail[0])) == '.' &&
           std::tolower(static_cast<unsigned char>(tail[1])) == 'r' &&
           std::tolower(static_cast<unsigned char>(tail[2])) == 'p' &&
           std::tolower(static_cast<unsigned char>(tail[3])) == 'm';
}

bool isExecutableFile(const std::string& path) {
    std::error_code ec;
    const fs::path p(path);
    return fs::is_regular_file(p, ec) && ::access(path.c_str(), X_OK) == 0;
}

}  // namespace

HelperArgs parseHelperArgs(const std::vector<std::string>& argv) {
    HelperArgs result;
    bool after_double_dash = false;

    for (std::size_t i = 0; i < argv.size(); ++i) {
        const std::string& arg = argv[i];
        if (!after_double_dash && arg == "--") {
            after_double_dash = true;
            continue;
        }
        if (!after_double_dash && !arg.empty() && arg[0] == '-') {
            if (arg == "--allow-unsigned") {
                result.allow_unsigned = true;
            } else if (arg == "--allow-downgrade") {
                result.allow_downgrade = true;
            } else if (arg == "--force") {
                result.force = true;
            } else if (arg == "--no-refresh") {
                result.no_refresh = true;
            } else if (arg == "--interactive") {
                result.interactive = true;
            } else if (arg == "--backend") {
                if (i + 1 >= argv.size()) {
                    throw HelperValidationError("--backend 缺少参数值。");
                }
                result.backend = argv[++i];
                if (result.backend != "zypper") {
                    throw HelperValidationError("不支持的后端：" + result.backend);
                }
            } else if (arg.rfind("--backend=", 0) == 0) {
                result.backend = arg.substr(10);
                if (result.backend != "zypper") {
                    throw HelperValidationError("不支持的后端：" + result.backend);
                }
            } else {
                throw HelperValidationError("未知参数：" + arg);
            }
            continue;
        }
        result.files.push_back(arg);
    }

    if (result.files.empty()) {
        throw HelperValidationError("未提供任何 RPM 文件路径。");
    }
    return result;
}

std::vector<std::string> validateTargetPaths(const std::vector<std::string>& raw_paths) {
    if (raw_paths.empty()) {
        throw HelperValidationError("未提供任何 RPM 文件路径。");
    }

    std::vector<std::string> validated;
    std::unordered_set<std::string> seen;

    for (const std::string& raw : raw_paths) {
        if (raw.empty() || raw.find('\0') != std::string::npos) {
            throw HelperValidationError("非法文件路径。");
        }

        std::error_code ec;
        const fs::path input_path(raw);
        if (!fs::exists(input_path, ec)) {
            throw HelperValidationError("找不到文件：" + raw);
        }

        const fs::path canonical_path = fs::canonical(input_path, ec);
        if (ec) {
            throw HelperValidationError("无法解析文件路径 " + raw + "：" + ec.message());
        }

        if (!fs::is_regular_file(canonical_path, ec)) {
            throw HelperValidationError("目标不是普通文件：" + raw);
        }

        const std::string real = canonical_path.string();
        if (!endsWithRpmInsensitive(real)) {
            throw HelperValidationError("仅允许安装 .rpm 扩展名文件：" + raw);
        }

        std::ifstream ifs(real, std::ios::binary);
        if (!ifs) {
            throw HelperValidationError("无法读取文件：" + raw);
        }
        std::array<std::uint8_t, 4> magic{};
        ifs.read(reinterpret_cast<char*>(magic.data()), static_cast<std::streamsize>(magic.size()));
        if (ifs.gcount() != static_cast<std::streamsize>(magic.size()) || magic != kRpmMagic) {
            throw HelperValidationError("文件头校验失败（非有效 RPM 包）：" + raw);
        }

        if (seen.insert(real).second) {
            validated.push_back(real);
        }
    }

    return validated;
}

std::string resolveZypperBinary() {
    const std::string preferred = "/usr/bin/zypper";
    if (isExecutableFile(preferred)) {
        return preferred;
    }

    const char* path_env = std::getenv("PATH");
    if (path_env != nullptr) {
        std::stringstream ss(path_env);
        std::string dir;
        while (std::getline(ss, dir, ':')) {
            if (dir.empty()) {
                continue;
            }
            const std::string candidate = (fs::path(dir) / "zypper").string();
            if (isExecutableFile(candidate)) {
                return candidate;
            }
        }
    }

    throw HelperValidationError("系统中未找到 zypper 可执行文件。");
}

std::vector<std::string> buildZypperCommand(
    const std::vector<std::string>& validated_paths,
    const HelperArgs& args,
    const std::string& zypper_bin_override) {
    if (args.backend != "zypper") {
        throw HelperValidationError("不支持的后端：" + args.backend);
    }

    const std::string binary =
        zypper_bin_override.empty() ? resolveZypperBinary() : zypper_bin_override;

    std::vector<std::string> cmd = {
        binary,
    };
    if (!args.interactive) {
        cmd.emplace_back("--non-interactive");
    }
    cmd.emplace_back("--xmlout");
    if (args.no_refresh) {
        cmd.emplace_back("--no-refresh");
    }
    cmd.emplace_back("install");
    cmd.emplace_back("--auto-agree-with-licenses");
    if (args.allow_unsigned) {
        cmd.emplace_back("--allow-unsigned-rpm");
    }
    if (args.allow_downgrade) {
        cmd.emplace_back("--allow-downgrade");
    }
    if (args.force) {
        cmd.emplace_back("--force");
    }
    cmd.emplace_back("--");
    cmd.insert(cmd.end(), validated_paths.begin(), validated_paths.end());
    return cmd;
}

}  // namespace rpm_helper
