#include "workload/cgroup.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unistd.h>

void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
int main() {
    char pattern[] = "/tmp/workload-cgroup-test-XXXXXX";
    const auto created = mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path dir(created);
    try {
        const auto put = [&](const char* file, const char* content) { std::ofstream(dir/file) << content; };
        put("cgroup.controllers", "cpu memory pids\n");
        put("cgroup.subtree_control", "cpu memory\n");
        put("cgroup.type", "domain\n");
        auto info = workload::inspect_cgroup(dir);
        require(!info.cgroup_v2, "fixture directory must not impersonate cgroup filesystem");
        require(info.available.size() == 3 && info.enabled.size() == 2 && info.type == "domain", "metadata parsed");
        put("cgroup.subtree_control", "\n");
        require(workload::inspect_cgroup(dir).enabled.empty(), "empty enabled set is valid");
        for (const char* bad : {"cpu cpu\n", "+cpu\n", "unknown\n", "cpu\nextra\n"}) {
            put("cgroup.subtree_control", bad);
            bool rejected = false;
            try { workload::inspect_cgroup(dir); } catch (const std::runtime_error&) { rejected = true; }
            require(rejected, "malformed controller metadata rejected");
        }
        put("cgroup.subtree_control", "\n");
        put("cgroup.type", "unexpected\n");
        bool rejected = false;
        try { workload::inspect_cgroup(dir); } catch (const std::runtime_error&) { rejected = true; }
        require(rejected, "invalid type rejected");
        std::filesystem::remove(dir / "cgroup.type");
        rejected = false;
        try { workload::inspect_cgroup(dir); } catch (const std::runtime_error&) { rejected = true; }
        require(rejected, "missing metadata rejected");
        std::filesystem::remove_all(dir);
        std::cout << "Cgroup metadata and filesystem identity checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::filesystem::remove_all(dir);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
