#include "helper/helper_lib.hpp"

#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {

volatile sig_atomic_t g_child_pid = -1;

void forwardSignal(int sig) {
    const pid_t pid = static_cast<pid_t>(g_child_pid);
    if (pid > 0) {
        ::kill(pid, sig);
    }
}

bool writeAll(int fd, const char* data, ssize_t len) {
    ssize_t written = 0;
    while (written < len) {
        const ssize_t n = ::write(fd, data + written, static_cast<std::size_t>(len - written));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        written += n;
    }
    return true;
}

int runInteractiveInPty(std::vector<std::string>& cmd) {
    struct termios tio{};
    ::memset(&tio, 0, sizeof(tio));
    tio.c_iflag = ICRNL | IXON;
    tio.c_oflag = OPOST;  // Keep ONLCR off so \n is not expanded to \r\n.
    tio.c_cflag = CS8 | CREAD | CLOCAL;
    tio.c_lflag = ICANON | ISIG;  // Keep ECHO off so answers do not pollute XML stdout.
    tio.c_cc[VINTR] = 3;
    tio.c_cc[VQUIT] = 28;
    tio.c_cc[VERASE] = 127;
    tio.c_cc[VKILL] = 21;
    tio.c_cc[VEOF] = 4;
    tio.c_cc[VMIN] = 1;
    tio.c_cc[VTIME] = 0;

    int master_fd = -1;
    int slave_fd = -1;
    if (::openpty(&master_fd, &slave_fd, nullptr, &tio, nullptr) != 0) {
        std::cerr << "[helper-error] 无法创建伪终端：" << std::strerror(errno) << std::endl;
        return 1;
    }

    const pid_t pid = ::fork();
    if (pid < 0) {
        std::cerr << "[helper-error] 无法启动子进程：" << std::strerror(errno) << std::endl;
        ::close(master_fd);
        ::close(slave_fd);
        return 1;
    }

    if (pid == 0) {
        ::close(master_fd);
        ::setsid();
        ::ioctl(slave_fd, TIOCSCTTY, 0);

        ::dup2(slave_fd, STDIN_FILENO);
        ::dup2(slave_fd, STDOUT_FILENO);
        if (slave_fd > STDERR_FILENO) {
            ::close(slave_fd);
        }

        ::setenv("TERM", "dumb", 1);
        ::setenv("LANG", "zh_CN.UTF-8", 0);

        std::vector<char*> exec_argv;
        exec_argv.reserve(cmd.size() + 1);
        for (std::string& item : cmd) {
            exec_argv.push_back(item.data());
        }
        exec_argv.push_back(nullptr);

        ::execv(cmd[0].c_str(), exec_argv.data());
        std::cerr << "[helper-error] 无法执行 " << cmd[0] << ": " << std::strerror(errno)
                  << std::endl;
        _exit(127);
    }

    ::close(slave_fd);
    g_child_pid = pid;

    struct sigaction sa{};
    sa.sa_handler = forwardSignal;
    ::sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    ::sigaction(SIGTERM, &sa, nullptr);
    ::sigaction(SIGINT, &sa, nullptr);

    bool stdin_open = true;
    char buf[4096];

    while (true) {
        struct pollfd fds[2]{};
        nfds_t nfds = 0;
        const int master_idx = 0;
        fds[nfds].fd = master_fd;
        fds[nfds].events = POLLIN;
        ++nfds;

        int stdin_idx = -1;
        if (stdin_open) {
            stdin_idx = static_cast<int>(nfds);
            fds[nfds].fd = STDIN_FILENO;
            fds[nfds].events = POLLIN;
            ++nfds;
        }

        const int ready = ::poll(fds, nfds, -1);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }

        if (stdin_idx >= 0 && (fds[stdin_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            const ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
            if (n > 0) {
                writeAll(master_fd, buf, n);
            } else if (n == 0 || (errno != EINTR && errno != EAGAIN)) {
                stdin_open = false;
            }
        }

        if (fds[master_idx].revents & (POLLIN | POLLHUP | POLLERR)) {
            const ssize_t n = ::read(master_fd, buf, sizeof(buf));
            if (n > 0) {
                writeAll(STDOUT_FILENO, buf, n);
            } else if (n == 0 || (errno != EINTR && errno != EAGAIN)) {
                break;
            }
        }
    }

    ::close(master_fd);

    int status = 0;
    while (::waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return 1;
        }
    }
    g_child_pid = -1;

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }
    if (WIFSIGNALED(status)) {
        return 128 + WTERMSIG(status);
    }
    return 1;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc >= 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        std::cout << "Usage: rpm-install-gui-helper [--backend zypper] [--interactive] "
                     "[--allow-unsigned] [--allow-downgrade] [--force] [--no-refresh] "
                     "[--] <file.rpm...>\n";
        return 0;
    }

    std::vector<std::string> args_vec;
    args_vec.reserve(static_cast<std::size_t>(argc > 1 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) {
        args_vec.emplace_back(argv[i]);
    }

    rpm_helper::HelperArgs parsed;
    std::vector<std::string> cmd;
    try {
        parsed = rpm_helper::parseHelperArgs(args_vec);
        const std::vector<std::string> validated = rpm_helper::validateTargetPaths(parsed.files);
        cmd = rpm_helper::buildZypperCommand(validated, parsed);
    } catch (const rpm_helper::HelperValidationError& exc) {
        std::cerr << "[helper-error] " << exc.what() << std::endl;
        return 2;
    }

    if (parsed.interactive) {
        return runInteractiveInPty(cmd);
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
