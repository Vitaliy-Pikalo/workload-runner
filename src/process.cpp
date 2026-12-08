#include "workload/process.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <chrono>
#include <limits>
#include <fcntl.h>
#include <spawn.h>
#include <poll.h>
#include <stdexcept>
#include <system_error>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace workload {
namespace {

void check(int error, const char* operation) {
    if (error != 0) throw std::system_error(error, std::generic_category(), operation);
}

class Fd {
public:
    explicit Fd(int descriptor = -1) : value(descriptor) {}
    ~Fd() { reset(); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    int get() const { return value; }
    void reset(int descriptor = -1) {
        // Linux releases the fd even if close reports EINTR: do not retry.
        if (value >= 0) close(value);
        value = descriptor;
    }
private:
    int value;
};

struct Pipe {
    Fd reader;
    Fd writer;
    Pipe() {
        int descriptors[2];
        if (pipe2(descriptors, O_CLOEXEC) < 0) check(errno, "pipe2");
        reader.reset(descriptors[0]);
        writer.reset(descriptors[1]);
        // Keep internal descriptors away from 0/1/2 even if the caller closed
        // its standard streams. This makes spawn dup/close ordering unambiguous.
        for (Fd* fd : {&reader, &writer}) {
            if (fd->get() < 3) {
                const int replacement = fcntl(fd->get(), F_DUPFD_CLOEXEC, 3);
                if (replacement < 0) check(errno, "duplicate pipe fd");
                fd->reset(replacement);
            }
        }
        const int flags = fcntl(reader.get(), F_GETFL);
        if (flags < 0 || fcntl(reader.get(), F_SETFL, flags | O_NONBLOCK) < 0)
            check(errno, "nonblocking pipe reader");
        // The write end remains blocking for normal child stdout semantics.
    }
};

class Actions {
public:
    Actions() { check(posix_spawn_file_actions_init(&value), "spawn actions init"); }
    ~Actions() { posix_spawn_file_actions_destroy(&value); }
    Actions(const Actions&) = delete;
    Actions& operator=(const Actions&) = delete;
    posix_spawn_file_actions_t value;
};

class Attributes {
public:
    Attributes() {
        check(posix_spawnattr_init(&value), "spawn attributes init");
    }
    ~Attributes() { posix_spawnattr_destroy(&value); }
    Attributes(const Attributes&) = delete;
    Attributes& operator=(const Attributes&) = delete;
    posix_spawnattr_t value;
};

class Child {
public:
    explicit Child(pid_t child) : pid(child) {}
    ~Child() {
        if (pid > 0) {
            kill(-pid, SIGKILL);
            kill(pid, SIGKILL);
            while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
        }
    }
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;
    void signal_group(int signal) const {
        if (kill(-pid, signal) < 0 && errno != ESRCH) check(errno, "signal workload group");
    }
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

void drain(Fd& fd, Capture& capture, std::size_t limit) {
    std::array<char, 8192> buffer{};
    // Bound work per turn so a constantly busy stream cannot starve the other.
    for (int batch = 0; batch < 16; ++batch) {
        const auto count = read(fd.get(), buffer.data(), buffer.size());
        if (count > 0) {
            const auto size = static_cast<std::size_t>(count);
            capture.bytes_seen += static_cast<std::uint64_t>(size);
            const auto retained = std::min(size, limit - capture.data.size());
            capture.data.append(buffer.data(), retained);
            capture.truncated = capture.truncated || retained < size;
        } else if (count == 0) {
            fd.reset();
            return;
        } else if (errno == EINTR) {
            continue;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return;
        } else {
            check(errno, "read child output");
        }
    }
}

} // namespace

Result run(const std::vector<std::string>& argv, Options options) {
    if (argv.empty() || argv.front().empty()) throw std::invalid_argument("command is empty");
    for (const auto duration : {options.timeout, options.termination_grace, options.drain_timeout}) {
        if (duration < std::chrono::milliseconds::zero() || duration > std::chrono::hours(24))
            throw std::invalid_argument("durations must be between zero and 24 hours");
    }
    std::vector<char*> args;
    args.reserve(argv.size() + 1);
    for (const auto& arg : argv) {
        if (arg.find('\0') != std::string::npos) throw std::invalid_argument("argument contains NUL");
        args.push_back(const_cast<char*>(arg.c_str()));
    }
    args.push_back(nullptr);

    Pipe out, err;
    Actions actions;
    check(posix_spawn_file_actions_addopen(&actions.value, STDIN_FILENO,
                                         "/dev/null", O_RDONLY, 0), "redirect stdin");
    check(posix_spawn_file_actions_adddup2(&actions.value, out.writer.get(), STDOUT_FILENO), "redirect stdout");
    check(posix_spawn_file_actions_adddup2(&actions.value, err.writer.get(), STDERR_FILENO), "redirect stderr");
    for (const int fd : {out.reader.get(), out.writer.get(), err.reader.get(), err.writer.get()})
        check(posix_spawn_file_actions_addclose(&actions.value, fd), "close child pipe fd");
    Attributes attributes;
    check(posix_spawnattr_setpgroup(&attributes.value, 0), "set workload group");
    sigset_t mask, defaults;
    sigemptyset(&mask);
    sigemptyset(&defaults);
    for (int signal : {SIGTERM, SIGINT, SIGHUP, SIGQUIT, SIGPIPE}) sigaddset(&defaults, signal);
    check(posix_spawnattr_setsigmask(&attributes.value, &mask), "set child signal mask");
    check(posix_spawnattr_setsigdefault(&attributes.value, &defaults), "set child signal defaults");
    check(posix_spawnattr_setflags(&attributes.value, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK
                                  | POSIX_SPAWN_SETSIGDEF), "set spawn flags");
    pid_t pid = -1;
    check(posix_spawnp(&pid, args.front(), &actions.value, &attributes.value, args.data(), environ), "spawn");
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    Child child(pid);
    const int descriptor = static_cast<int>(syscall(SYS_pidfd_open, pid, 0));
    if (descriptor < 0) check(errno, "pidfd_open (requires Linux 5.3+)");
    Fd exited_fd(descriptor);
    out.writer.reset();
    err.writer.reset();
    Result result;
    bool exited = false;
    enum class Phase { running, terminating, killing };
    auto phase = Phase::running;
    const auto execution_deadline = started + options.timeout;
    auto phase_deadline = started;
    for (;;) {
        const auto now = Clock::now();
        if (phase == Phase::running) {
            if (exited) {
                child.signal_group(SIGKILL);
                phase = Phase::killing;
                phase_deadline = now + options.drain_timeout;
            } else if (options.timeout.count() != 0 && now >= execution_deadline) {
                result.timed_out = true;
                child.signal_group(SIGTERM);
                phase = Phase::terminating;
                phase_deadline = now + options.termination_grace;
            }
        }
        if (phase == Phase::terminating && now >= phase_deadline) {
            // Always escalate the group, even if its original parent exited
            // during grace. A descendant may still be running with closed pipes.
            child.signal_group(SIGKILL);
            result.timeout_escalated = true;
            phase = Phase::killing;
            phase_deadline = now + options.drain_timeout;
        }
        bool pipes_open = out.reader.get() >= 0 || err.reader.get() >= 0;
        if (phase == Phase::killing && pipes_open && now >= phase_deadline) {
            result.output_complete = false;
            out.reader.reset();
            err.reader.reset();
            pipes_open = false;
        }
        if (phase == Phase::killing && exited && !pipes_open) break;

        int wait_ms = -1;
        if ((phase == Phase::running && options.timeout.count() != 0)
            || phase == Phase::terminating || (phase == Phase::killing && pipes_open)) {
            const auto deadline = phase == Phase::running ? execution_deadline : phase_deadline;
            const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
            wait_ms = static_cast<int>(std::clamp<std::int64_t>(remaining, 0, std::numeric_limits<int>::max()));
        }
        pollfd fds[3] = {{out.reader.get(), POLLIN, 0}, {err.reader.get(), POLLIN, 0},
                         {exited_fd.get(), POLLIN, 0}};
        const int ready = poll(fds, 3, wait_ms);
        // Return to the state machine to recalculate remaining time after every
        // interrupt; repeatedly restarting a full relative timeout would drift.
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) check(errno, "poll child output");
        for (const auto& fd : fds) {
            if ((fd.revents & POLLNVAL) != 0) check(EBADF, "invalid output fd");
        }
        if (fds[0].revents != 0) drain(out.reader, result.out, options.output_limit);
        if (fds[1].revents != 0) drain(err.reader, result.err, options.output_limit);
        if (fds[2].revents != 0) {
            // pidfd readability observes exit without reaping. Holding the
            // direct child as a zombie pins its PID while we signal its group.
            exited = true;
            exited_fd.reset();
        }
    }
    const int status = child.wait();
    result.elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started);
    if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) result.signal = WTERMSIG(status);
    else throw std::runtime_error("unexpected child wait status");
    return result;
}

} // namespace workload
