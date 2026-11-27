#include "helper/helper_lib.hpp"

#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char* argv[]) {
    if (argc >= 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        std::cout << "Usage: rpm-install-gui-helper [--backend zypper] [--allow-unsigned] "
                     "[--allow-downgrade] [--force] [--no-refresh] [--] <file.rpm...>\n";
        return 0;
    }

    std::vector<std::string> args_vec;
    args_vec.reserve(static_cast<std::size_t>(argc > 1 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) {
        args_vec.emplace_back(argv[i]);
    }

    std::vector<std::string> cmd;
    try {
        const rpm_helper::HelperArgs parsed = rpm_helper::parseHelperArgs(args_vec);
        const std::vector<std::string> validated = rpm_helper::validateTargetPaths(parsed.files);
        cmd = rpm_helper::buildZypperCommand(validated, parsed);
    } catch (const rpm_helper::HelperValidationError& exc) {
        std::cerr << "[helper-error] " << exc.what() << std::endl;
        return 2;
    }

    // Preserve zypper localized XML status messages unless explicitly overridden.
    ::setenv("LANG", "zh_CN.UTF-8", 0);

    std::vector<char*> exec_argv;
    exec_argv.reserve(cmd.size() + 1);
    for (std::string& item : cmd) {
        exec_argv.push_back(item.data());
    }
    exec_argv.push_back(nullptr);

    ::execv(cmd[0].c_str(), exec_argv.data());
    std::cerr << "[helper-error] 无法执行 " << cmd[0] << ": " << std::strerror(errno) << std::endl;
    return 127;
}
