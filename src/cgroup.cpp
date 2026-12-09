#include "workload/cgroup.hpp"
#include <algorithm>
#include <cerrno>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <sys/vfs.h>
#include <linux/magic.h>

namespace workload {
namespace {
std::vector<std::string> words(const std::filesystem::path& path) {
    std::ifstream stream(path);
    if (!stream) throw std::runtime_error("cannot read cgroup metadata: " + path.string());
    std::string text;
    std::getline(stream, text);
    if (stream.bad()) throw std::runtime_error("failed reading cgroup metadata: " + path.string());
    // Kernel metadata is one bounded line; reject unexpected extra content.
    if (text.size() > 4096 || stream.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("malformed cgroup metadata: " + path.string());
    std::istringstream input(text);
    std::vector<std::string> result;
    for (std::string word; input >> word;) result.push_back(word);
    return result;
}
void validate_controllers(const std::vector<std::string>& controllers) {
    std::vector<std::string> seen;
    for (const auto& controller : controllers) {
        if (controller.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos
            || std::find(seen.begin(), seen.end(), controller) != seen.end())
            throw std::runtime_error("invalid or duplicate cgroup controller");
        seen.push_back(controller);
    }
}
}
CgroupInfo inspect_cgroup(const std::filesystem::path& directory) {
    struct statfs filesystem{};
    if (statfs(directory.c_str(), &filesystem) < 0)
        throw std::system_error(errno, std::generic_category(), "inspect cgroup directory");
    CgroupInfo info;
    info.cgroup_v2 = filesystem.f_type == CGROUP2_SUPER_MAGIC;
    info.available = words(directory / "cgroup.controllers");
    info.enabled = words(directory / "cgroup.subtree_control");
    validate_controllers(info.available);
    validate_controllers(info.enabled);
    for (const auto& enabled : info.enabled) {
        if (std::find(info.available.begin(), info.available.end(), enabled) == info.available.end())
            throw std::runtime_error("enabled controller absent from available controllers");
    }
    // The hierarchy root has no cgroup.type file. Recognize it only at a real
    // filesystem boundary; missing type elsewhere remains an error.
    struct statfs parent_fs{};
    const auto parent = std::filesystem::canonical(directory).parent_path();
    if (info.cgroup_v2 && !std::filesystem::exists(directory / "cgroup.type")
        && statfs(parent.c_str(), &parent_fs) == 0 && parent_fs.f_type != CGROUP2_SUPER_MAGIC) {
        info.type = "root";
        return info;
    }
    auto type = words(directory / "cgroup.type");
    for (const auto& word : type) { if (!info.type.empty()) info.type += ' '; info.type += word; }
    if (info.type != "domain" && info.type != "domain threaded" && info.type != "domain invalid"
        && info.type != "threaded") throw std::runtime_error("unrecognized cgroup type");
    return info;
}
}
