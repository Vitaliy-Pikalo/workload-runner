#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace workload {
struct CgroupInfo {
    bool cgroup_v2 = false;
    std::string type;
    std::vector<std::string> available;
    std::vector<std::string> enabled;
};
// Read-only observations, not a delegation or enforcement guarantee.
// Throws on unreadable or malformed metadata. Never writes to the hierarchy.
CgroupInfo inspect_cgroup(const std::filesystem::path& directory);
}
