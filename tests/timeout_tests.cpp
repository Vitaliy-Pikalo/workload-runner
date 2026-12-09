#include "workload/process.hpp"

#include <cerrno>
#include <csignal>
#include <iostream>
#include <stdexcept>
#include <sys/prctl.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// Only this test harness adopts orphans. The library must never alter the
// application's process-wide subreaper setting to clean up one workload.
class Descendant {
public:
    explicit Descendant(const std::string& output) : pid(static_cast<pid_t>(std::stoi(output))) {
        require(pid > 1, "valid fixture descendant PID");
    }
    ~Descendant() {
        if (pid > 0) {
            kill(pid, SIGKILL);
            while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
        }
    }
    void require_killed() {
        int status = 0;
        pid_t got;
        do { got = waitpid(pid, &status, WNOHANG); } while (got < 0 && errno == EINTR);
        // A successful kill is asynchronous; allow the kernel to schedule exit.
        for (int attempt = 0; got == 0 && attempt < 100; ++attempt) {
            usleep(10000);
            do { got = waitpid(pid, &status, WNOHANG); } while (got < 0 && errno == EINTR);
        }
        require(got == pid && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL,
                "descendant must have been killed by runner, not by test cleanup");
        pid = -1;
    }
    bool alive() const { return kill(pid, 0) == 0; }
private:
    pid_t pid;
};

volatile sig_atomic_t interrupts = 0;
void tick(int) { interrupts = interrupts + 1; }

} // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "fixture path required");
        const std::string fixture = argv[1];
        require(prctl(PR_SET_CHILD_SUBREAPER, 1) == 0, "enable test-only orphan adoption");
        workload::Options options;
        // Allow instrumented fixtures to start under host contention. The
        // property under test is cleanup after expiry, not a 150 ms launch SLA.
        options.timeout = std::chrono::milliseconds(1000);
        options.termination_grace = std::chrono::milliseconds(60);
        options.drain_timeout = std::chrono::milliseconds(100);

        for (const char* mode : {"fork-stubborn", "fork-closed"}) {
            const auto result = workload::run({fixture, mode}, options);
            Descendant descendant(result.out.data);
            require(result.timed_out && result.exit_code == 0 && result.timeout_escalated,
                    "parent can exit zero during grace while descendant still needs KILL");
            require(result.output_complete, "in-group holders reach EOF after cleanup");
            descendant.require_killed();
        }

        const auto detached = workload::run({fixture, "fork-detached"}, options);
        Descendant escaped(detached.out.data);
        require(detached.exit_code == 0 && !detached.timed_out, "normal parent exit precedes deadline");
        require(!detached.output_complete && detached.elapsed < std::chrono::seconds(3),
                "escaped holder must hit bounded capture deadline");
        require(!detached.out.truncated && escaped.alive(),
                "incomplete output differs from truncation and escaped process is outside guarantee");

        const auto busy = workload::run({fixture, "busy-output"}, options);
        require(busy.timed_out && busy.signal == SIGKILL && busy.out.truncated,
                "continuous output cannot starve timeout transitions");
        require(busy.elapsed < std::chrono::seconds(3), "busy output deadline remains bounded");

        struct sigaction action{}, previous{};
        action.sa_handler = tick;
        sigemptyset(&action.sa_mask);
        require(sigaction(SIGALRM, &action, &previous) == 0, "install interrupted-wait test handler");
        const itimerval timer{{0, 5000}, {0, 5000}};
        require(setitimer(ITIMER_REAL, &timer, nullptr) == 0, "start interrupt timer");
        const auto interrupted = workload::run({fixture, "sleep", "5000"}, options);
        const itimerval disabled{};
        setitimer(ITIMER_REAL, &disabled, nullptr);
        sigaction(SIGALRM, &previous, nullptr);
        require(interrupts > 5 && interrupted.timed_out && interrupted.elapsed < std::chrono::seconds(3),
                "EINTR must not restart the original timeout budget");

        // All ordinary direct children must already be reaped by the library.
        // The escaped fixture remains intentionally owned by its RAII test guard.
        int status = 0;
        require(waitpid(-1, &status, WNOHANG) == 0, "no waitable direct-child zombies remain");
        std::cout << "Descendant cleanup, escaped-session boundary, busy output and EINTR checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
