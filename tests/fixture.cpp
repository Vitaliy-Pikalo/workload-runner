#include <algorithm>
#include <csignal>
#include <cerrno>
#include <cstdlib>
#include <chrono>
#include <thread>
#include <string>
#include <unistd.h>

void write_all(int fd, const std::string& data) {
    std::size_t offset = 0;
    while (offset < data.size()) {
        const auto count = write(fd, data.data() + offset, data.size() - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) std::exit(5);
        offset += static_cast<std::size_t>(count);
    }
}

void finish_on_term(int) { _exit(0); }

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string mode = argv[1];
    if (mode == "exit" && argc == 3) return std::stoi(argv[2]);
    if (mode == "signal") { std::raise(SIGTERM); return 3; }
    if (mode == "sleep" && argc == 3) {
        std::this_thread::sleep_for(std::chrono::milliseconds(std::stoll(argv[2])));
        return 0;
    }
    if (mode == "ignore-term" || mode == "handle-term" || mode == "silent-sleep" || mode == "busy-output") {
        alarm(10);
        if (mode == "ignore-term") std::signal(SIGTERM, SIG_IGN);
        if (mode == "handle-term") std::signal(SIGTERM, finish_on_term);
        if (mode == "busy-output") {
            std::signal(SIGTERM, SIG_IGN);
            for (;;) write_all(STDOUT_FILENO, std::string(8192, 'B'));
        }
        if (mode == "silent-sleep") { close(1); close(2); }
        else write_all(STDOUT_FILENO, "ready\n");
        for (;;) pause();
    }
    if (mode == "group") {
        write_all(STDOUT_FILENO, std::to_string(getpid()) + ":" + std::to_string(getpgrp()));
        return 0;
    }
    if (mode == "fork-holder" || mode == "fork-stubborn" || mode == "fork-detached" || mode == "fork-closed") {
        alarm(10);
        const bool parent_waits = mode == "fork-stubborn" || mode == "fork-closed";
        if (parent_waits) std::signal(SIGTERM, finish_on_term);
        int ready[2];
        if (pipe(ready) < 0) return 6;
        const pid_t child = fork();
        if (child < 0) return 6;
        if (child == 0) {
            close(ready[0]);
            alarm(10); // external safety guard if a test regresses
            if (mode == "fork-detached" && setsid() < 0) _exit(7);
            if (parent_waits) std::signal(SIGTERM, SIG_IGN);
            if (mode == "fork-closed") { close(1); close(2); }
            write_all(ready[1], "R");
            close(ready[1]);
            for (;;) pause();
        }
        close(ready[1]);
        char byte;
        if (read(ready[0], &byte, 1) != 1) return 6;
        close(ready[0]);
        write_all(STDOUT_FILENO, std::to_string(child));
        if (parent_waits) for (;;) pause();
        return 0; // descendant still holds both capture pipes
    }
    if (mode == "stdin") {
        char byte;
        return read(STDIN_FILENO, &byte, 1) == 0 ? 0 : 4;
    }
    if (mode == "flood" && argc == 3) {
        std::size_t remaining = std::stoull(argv[2]);
        while (remaining > 0) {
            const auto size = std::min(remaining, std::size_t{4096});
            write_all(STDOUT_FILENO, std::string(size, 'O'));
            write_all(STDERR_FILENO, std::string(size, 'E'));
            remaining -= size;
        }
        return 0;
    }
    if (mode == "binary") {
        write_all(STDOUT_FILENO, std::string("a\0b\xff", 4));
        write_all(STDERR_FILENO, "error\n");
        return 0;
    }
    if (mode == "args") {
        for (int i = 2; i < argc; ++i) {
            const std::string arg = argv[i];
            write_all(STDOUT_FILENO, std::to_string(arg.size()) + ":" + arg);
        }
        return 0;
    }
    return 2;
}
