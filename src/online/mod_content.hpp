#pragma once
#include <filesystem>
#include <string>

namespace racer::online {
std::string mod_content_fingerprint(const std::filesystem::path& path);
}
