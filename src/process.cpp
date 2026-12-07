#include "workload/process.hpp"

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <stdexcept>
#include <system_error>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace workload {
namespace {

void check(int error, const char* operation) {
    if (error != 0) throw std::system_error(error, std::generic_category(), operation);
}

class Actions {
public:
    Actions() { check(posix_spawn_file_actions_init(&value), "spawn actions init"); }
    ~Actions() { posix_spawn_file_actions_destroy(&value); }
    Actions(const Actions&) = delete;
    Actions& operator=(const Actions&) = delete;
    posix_spawn_file_actions_t value;
};

class Child {
public:
    explicit Child(pid_t child) : pid(child) {}
    ~Child() {
        if (pid > 0) {
            kill(pid, SIGKILL);
            while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
        }
    }
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;
    int wait() {
        int status = 0;
        pid_t got;
        do { got = waitpid(pid, &status, 0); } while (got < 0 && errno == EINTR);
        if (got < 0) check(errno, "waitpid");
        pid = -1;
        return status;
    }
private:
    pid_t pid;
};

} // namespace

Result run(const std::vector<std::string>& argv) {
    if (argv.empty() || argv.front().empty()) throw std::invalid_argument("command is empty");
    std::vector<char*> args;
    args.reserve(argv.size() + 1);
    for (const auto& arg : argv) {
        if (arg.find('\0') != std::string::npos) throw std::invalid_argument("argument contains NUL");
        args.push_back(const_cast<char*>(arg.c_str()));
    }
    args.push_back(nullptr);

    Actions actions;
    check(posix_spawn_file_actions_addopen(&actions.value, STDIN_FILENO,
                                         "/dev/null", O_RDONLY, 0), "redirect stdin");
    pid_t pid = -1;
    check(posix_spawnp(&pid, args.front(), &actions.value, nullptr, args.data(), environ), "spawn");
    Child child(pid);
    const int status = child.wait();
    Result result;
    if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) result.signal = WTERMSIG(status);
    else throw std::runtime_error("unexpected child wait status");
    return result;
}

} // namespace workload
