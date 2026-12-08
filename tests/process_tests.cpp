#include "workload/process.hpp"

#include <cerrno>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <system_error>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <unistd.h>

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "fixture path required");
        const std::string fixture = argv[1];
        require(workload::run({fixture, "exit", "0"}).exit_code == 0, "success exit");
        require(workload::run({fixture, "exit", "42"}).exit_code == 42, "nonzero exit");
        require(workload::run({fixture, "exit", "127"}).exit_code == 127, "real exit 127");
        const auto signaled = workload::run({fixture, "signal"});
        require(signaled.exit_code == -1 && signaled.signal == SIGTERM, "signal status");
        require(workload::run({fixture, "stdin"}).exit_code == 0, "stdin must be EOF");
        require(workload::run({"true"}).exit_code == 0, "PATH lookup");
        const auto group = workload::run({fixture, "group"}).out.data;
        const auto separator = group.find(':');
        require(separator != std::string::npos && group.substr(0, separator) == group.substr(separator + 1),
                "child must lead its own process group");
        // Only the test harness becomes a subreaper, allowing it to verify and
        // reap the orphaned fixture. The library changes no process-wide policy.
        require(prctl(PR_SET_CHILD_SUBREAPER, 1) == 0, "enable fixture adoption");
        const auto holder = workload::run({fixture, "fork-holder"});
        require(holder.exit_code == 0, "direct child exits normally with a pipe holder");
        const auto descendant = static_cast<pid_t>(std::stoi(holder.out.data));
        int descendant_status = 0;
        require(waitpid(descendant, &descendant_status, 0) == descendant
                    && WIFSIGNALED(descendant_status) && WTERMSIG(descendant_status) == SIGKILL,
                "remaining process-group member killed and adopted by test harness");
        workload::Options deadline;
        deadline.timeout = std::chrono::milliseconds(150);
        deadline.termination_grace = std::chrono::milliseconds(50);
        const auto normal = workload::run({fixture, "exit", "0"}, deadline);
        require(!normal.timed_out && normal.output_complete, "short command completes before deadline");
        const auto sleeper = workload::run({fixture, "sleep", "5000"}, deadline);
        require(sleeper.timed_out && sleeper.signal == SIGTERM, "sleeping child times out");
        const auto stubborn = workload::run({fixture, "ignore-term"}, deadline);
        require(stubborn.timed_out && stubborn.timeout_escalated && stubborn.signal == SIGKILL,
                "ignored TERM escalates to KILL");
        require(stubborn.out.data == "ready\n" && stubborn.output_complete, "timeout preserves captured output");
        require(stubborn.elapsed >= deadline.timeout + deadline.termination_grace
                    && stubborn.elapsed < std::chrono::seconds(3), "deadline and grace timing");
        const auto graceful = workload::run({fixture, "handle-term"}, deadline);
        require(graceful.timed_out && graceful.exit_code == 0, "timeout is independent of exit zero");
        const auto silent = workload::run({fixture, "silent-sleep"}, deadline);
        require(silent.timed_out && silent.signal == SIGTERM, "closed output pipes do not disable deadline");
        struct sigaction ignored{}, saved_action{}, observed_action{};
        ignored.sa_handler = SIG_IGN;
        sigemptyset(&ignored.sa_mask);
        sigset_t blocked, saved_mask, observed_mask;
        sigemptyset(&blocked);
        sigaddset(&blocked, SIGTERM);
        require(sigaction(SIGTERM, &ignored, &saved_action) == 0, "ignore TERM in test parent");
        require(sigprocmask(SIG_BLOCK, &blocked, &saved_mask) == 0, "block TERM in test parent");
        const auto inherited = workload::run({fixture, "sleep", "5000"}, deadline);
        sigaction(SIGTERM, nullptr, &observed_action);
        sigprocmask(SIG_SETMASK, nullptr, &observed_mask);
        sigaction(SIGTERM, &saved_action, nullptr);
        sigprocmask(SIG_SETMASK, &saved_mask, nullptr);
        require(inherited.timed_out && inherited.signal == SIGTERM,
                "child must start with unblocked default TERM despite parent policy");
        require(observed_action.sa_handler == SIG_IGN && sigismember(&observed_mask, SIGTERM) == 1,
                "spawn attributes must preserve parent signal policy");
        auto bad_deadline = deadline;
        bad_deadline.timeout = std::chrono::milliseconds(-1);
        bool invalid_deadline = false;
        try { workload::run({fixture, "exit", "0"}, bad_deadline); }
        catch (const std::invalid_argument&) { invalid_deadline = true; }
        require(invalid_deadline, "negative deadline rejected");
        bool launch_failed = false;
        try { workload::run({"/workload-runner-nonexistent-command"}); }
        catch (const std::system_error& e) { launch_failed = e.code().value() == ENOENT; }
        require(launch_failed, "missing executable must fail to launch");
        bool invalid = false;
        try { workload::run({}); } catch (const std::invalid_argument&) { invalid = true; }
        require(invalid, "empty argv rejected");
        invalid = false;
        try { workload::run({fixture, std::string("a\0b", 3)}); }
        catch (const std::invalid_argument&) { invalid = true; }
        require(invalid, "embedded NUL rejected");
        const auto binary = workload::run({fixture, "binary"});
        require(binary.out.data == std::string("a\0b\xff", 4), "binary stdout preserved");
        require(binary.err.data == "error\n", "stderr separate");
        const auto args = workload::run({fixture, "args", "a b", "", "$(echo bad)", "*"});
        require(args.out.data == "3:a b0:11:$(echo bad)1:*", "arguments must remain literal");

        constexpr std::size_t emitted = 3 * 1024 * 1024;
        const auto flood = workload::run({fixture, "flood", std::to_string(emitted)}, {12345});
        require(flood.exit_code == 0, "heavy output child finishes");
        require(flood.out.data == std::string(12345, 'O'), "stdout retention prefix");
        require(flood.err.data == std::string(12345, 'E'), "stderr retention prefix");
        require(flood.out.bytes_seen == emitted && flood.err.bytes_seen == emitted, "drain all output");
        require(flood.out.truncated && flood.err.truncated, "truncation flags");
        const auto zero = workload::run({fixture, "flood", "9000"}, {0});
        require(zero.out.data.empty() && zero.err.data.empty(), "zero limit retains nothing");
        require(zero.out.bytes_seen == 9000 && zero.err.bytes_seen == 9000, "zero limit still drains");
        require(zero.out.truncated && zero.err.truncated, "zero limit reports truncation");
        const auto exact = workload::run({fixture, "flood", "32"}, {32});
        require(!exact.out.truncated && !exact.err.truncated, "exact limit is not truncated");

        const auto fd_count = [] {
            std::size_t count = 0;
            for ([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator("/proc/self/fd"))
                ++count;
            return count;
        };
        const auto before = fd_count();
        for (int i = 0; i < 30; ++i) {
            require(workload::run({fixture, "binary"}).exit_code == 0, "repeated execution");
            try { workload::run({"/workload-runner-nonexistent-command"}); }
            catch (const std::system_error&) {}
        }
        require(fd_count() == before, "descriptors leaked across launch/capture failures or success");

        // Exercise pipe descriptors being allocated as 0/1/2 in a disposable
        // subprocess, leaving the test harness's standard streams untouched.
        const pid_t probe = fork();
        require(probe >= 0, "fork closed-fd probe");
        if (probe == 0) {
            close(0); close(1); close(2);
            try {
                const auto result = workload::run({fixture, "binary"});
                _exit(result.exit_code == 0 && result.out.data == std::string("a\0b\xff", 4)
                      && result.err.data == "error\n" ? 0 : 1);
            } catch (...) { _exit(2); }
        }
        int probe_status = 0;
        pid_t waited;
        do { waited = waitpid(probe, &probe_status, 0); } while (waited < 0 && errno == EINTR);
        require(waited == probe && WIFEXITED(probe_status) && WEXITSTATUS(probe_status) == 0,
                "capture with closed standard descriptors");
        std::cout << "Execution, capture, descriptor lifetime and closed-stdio checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
