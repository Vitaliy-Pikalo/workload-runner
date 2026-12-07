#include <csignal>
#include <cstdlib>
#include <string>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string mode = argv[1];
    if (mode == "exit" && argc == 3) return std::stoi(argv[2]);
    if (mode == "signal") { std::raise(SIGTERM); return 3; }
    if (mode == "stdin") {
        char byte;
        return read(STDIN_FILENO, &byte, 1) == 0 ? 0 : 4;
    }
    return 2;
}
