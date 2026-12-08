#pragma once

#include <string>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace workload {

struct Capture {
    std::string data;
    std::uint64_t bytes_seen = 0;
    bool truncated = false;
};

struct Options {
    // Prefix retained independently for stdout and stderr. Excess is drained.
    std::size_t output_limit = 64 * 1024;
    // Zero timeout disables the execution deadline. All durations: 0..24 hours.
    std::chrono::milliseconds timeout{0};
    std::chrono::milliseconds termination_grace{100};
    std::chrono::milliseconds drain_timeout{100};
};

struct Result {
    // Exactly one of exit_code and signal is populated (the other is -1/0).
    int exit_code = -1;
    int signal = 0;
    bool timed_out = false;
    bool timeout_escalated = false;
    bool output_complete = true;
    std::chrono::milliseconds elapsed{0};
    Capture out;
    Capture err;
};

// Executes argv directly, searching PATH if argv[0] contains no slash.
// stdin is /dev/null. Throws invalid_argument for invalid argv, or system_error
// on setup/launch/wait failure. A successfully launched program exiting 127 is
// a normal Result, distinct from a failure to launch.
Result run(const std::vector<std::string>& argv, Options options = {});

} // namespace workload
