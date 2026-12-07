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
        std::cout << "21 execution and capture checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
