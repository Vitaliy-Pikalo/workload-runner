#include "workload/process.hpp"
#include "workload/cgroup.hpp"

#include <algorithm>
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace {

constexpr std::size_t max_limit = 64 * 1024 * 1024;

std::string base64(std::string_view input) {
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string output;
    output.reserve(((input.size() + 2) / 3) * 4);
    for (std::size_t i = 0; i < input.size(); i += 3) {
        const unsigned a = static_cast<unsigned char>(input[i]);
        const unsigned b = i + 1 < input.size() ? static_cast<unsigned char>(input[i + 1]) : 0;
        const unsigned c = i + 2 < input.size() ? static_cast<unsigned char>(input[i + 2]) : 0;
        output += alphabet[a >> 2];
        output += alphabet[((a & 3U) << 4) | (b >> 4)];
        output += i + 1 < input.size() ? alphabet[((b & 15U) << 2) | (c >> 6)] : '=';
        output += i + 2 < input.size() ? alphabet[c & 63U] : '=';
    }
    return output;
}

void usage(std::ostream& out) {
    out << "Inspection: workload-runner --inspect-cgroup DIRECTORY\n";
    out << "Usage: workload-runner [--output-limit BYTES] [--timeout-ms MS]\n"
        << "       [--grace-ms MS] [--drain-ms MS] -- PROGRAM [ARG ...]\n"
        << "Run PROGRAM directly and emit one JSON result. stdin is /dev/null.\n"
        << "Output is base64-encoded to preserve arbitrary bytes. Retain a prefix\n"
        << "of each stream (default 65536 bytes, max 67108864); drain excess.\n"
        << "Timeout 0 disables the deadline; grace/drain default to 100 ms.\n"
        << "Durations must be integers from 0 to 86400000 ms. Timeout exits 124.\n"
        << "Cleanup covers the workload process group; this is not isolation.\n";
}

void print_capture(const workload::Capture& capture) {
    std::cout << "{\"encoding\":\"base64\",\"data\":\"" << base64(capture.data)
              << "\",\"bytes_seen\":" << capture.bytes_seen
              << ",\"bytes_retained\":" << capture.data.size()
              << ",\"truncated\":" << (capture.truncated ? "true" : "false") << '}';
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--inspect-cgroup") {
        if (argc != 3) { usage(std::cerr); return 2; }
        try {
            const auto info = workload::inspect_cgroup(argv[2]);
            std::cout << "filesystem=" << (info.cgroup_v2 ? "cgroup2" : "other")
                      << "\ntype=" << info.type << "\navailable=";
            for (const auto& controller : info.available) std::cout << controller << ' ';
            std::cout << "\nenabled_for_children=";
            for (const auto& controller : info.enabled) std::cout << controller << ' ';
            std::cout << "\ndelegation=not_verified\nenforcement=not_implemented\n";
            return info.cgroup_v2 ? 0 : 3;
        } catch (const std::exception& error) {
            std::cerr << "workload-runner: " << error.what() << '\n';
            return 125;
        }
    }
    workload::Options options;
    std::vector<std::string> command;
    try {
        int i = 1;
        while (i < argc && std::string_view(argv[i]) != "--") {
            const std::string_view arg = argv[i++];
            if (arg == "--help" && argc == 2) { usage(std::cout); return 0; }
            if ((arg != "--output-limit" && arg != "--timeout-ms" && arg != "--grace-ms"
                 && arg != "--drain-ms") || i == argc)
                throw std::invalid_argument("expected a runner option with an integer or -- PROGRAM");
            const std::string_view value = argv[i++];
            std::size_t limit = 0;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), limit);
            if (value.empty() || parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()
                || limit > (arg == "--output-limit" ? max_limit : std::size_t{86400000}))
                throw std::invalid_argument("runner option is outside its documented integer range");
            if (arg == "--output-limit") options.output_limit = limit;
            else {
                const std::chrono::milliseconds duration(static_cast<std::int64_t>(limit));
                if (arg == "--timeout-ms") options.timeout = duration;
                else if (arg == "--grace-ms") options.termination_grace = duration;
                else options.drain_timeout = duration;
            }
        }
        if (i == argc || ++i == argc) throw std::invalid_argument("missing -- PROGRAM");
        for (; i < argc; ++i) command.emplace_back(argv[i]);
        if (command.front().empty()) throw std::invalid_argument("command is empty");
    } catch (const std::invalid_argument& error) {
        std::cerr << "workload-runner: " << error.what() << '\n';
        usage(std::cerr);
        return 2;
    }

    try {
        const auto result = workload::run(command, options);
        std::cout << "{\"status\":\"" << (result.signal == 0 ? "exited" : "signaled")
                  << "\",\"exit_code\":";
        if (result.signal == 0) std::cout << result.exit_code;
        else std::cout << "null";
        std::cout << ",\"signal\":";
        if (result.signal != 0) std::cout << result.signal;
        else std::cout << "null";
        std::cout << ",\"timed_out\":" << (result.timed_out ? "true" : "false")
                  << ",\"timeout_escalated\":" << (result.timeout_escalated ? "true" : "false")
                  << ",\"output_complete\":" << (result.output_complete ? "true" : "false")
                  << ",\"elapsed_ms\":" << result.elapsed.count()
                  << ",\"stdout\":";
        print_capture(result.out);
        std::cout << ",\"stderr\":";
        print_capture(result.err);
        std::cout << "}\n";
        std::cout.flush();
        if (!std::cout) return 125;
        if (result.timed_out) return 124;
        return result.signal != 0 ? std::min(255, 128 + result.signal) : result.exit_code;
    } catch (const std::exception& error) {
        std::cerr << "workload-runner: " << error.what() << '\n';
        return 125;
    }
}
