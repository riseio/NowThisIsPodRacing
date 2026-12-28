#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace racer::local_aot {
std::filesystem::path long_path(const std::filesystem::path& path);
int run_tool(const std::vector<std::string>& arguments, const std::filesystem::path& folder,
    const std::filesystem::path& log, const std::function<bool()>& stopped);
}
