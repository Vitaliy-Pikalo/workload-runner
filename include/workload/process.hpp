#pragma once

#include <string>
#include <vector>

namespace workload {

struct Result {
    // Exactly one of exit_code and signal is populated (the other is -1/0).
    int exit_code = -1;
    int signal = 0;
};

// Executes argv directly, searching PATH if argv[0] contains no slash.
// stdin is /dev/null. Throws invalid_argument for invalid argv, or system_error
// on setup/launch/wait failure. A successfully launched program exiting 127 is
// a normal Result, distinct from a failure to launch.
Result run(const std::vector<std::string>& argv);

} // namespace workload
