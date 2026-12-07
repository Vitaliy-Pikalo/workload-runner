#include "workload/process.hpp"

#include <cerrno>
#include <csignal>
#include <iostream>
#include <stdexcept>
#include <system_error>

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
        std::cout << "9 execution checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
