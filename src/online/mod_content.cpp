#include "online/mod_content.hpp"
#include "librecomp/mods.hpp"
#include <mbedtls/sha256.h>
#include <array>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>

namespace racer::online {
std::string mod_content_fingerprint(const std::filesystem::path& path) {
    using namespace recomp::mods;
    ModOpenError error;
    std::unique_ptr<ModFileHandle> handle;
    std::set<std::string> names;
    if (std::filesystem::is_directory(path)) {
        handle = std::make_unique<LooseModFileHandle>(path, error);
        for (const auto& entry : std::filesystem::recursive_directory_iterator(path))
            if (entry.is_regular_file()) names.insert(entry.path().lexically_relative(path).generic_string());
    } else {
        auto zip = std::make_unique<ZipModFileHandle>(path, error);
        if (error != ModOpenError::Good) throw std::runtime_error("Cannot open an enabled gameplay mod");
        const auto count = mz_zip_reader_get_num_files(zip->archive.get());
        for (mz_uint i = 0; i < count; ++i) {
            if (mz_zip_reader_is_file_a_directory(zip->archive.get(), i)) continue;
            const auto length = mz_zip_reader_get_filename(zip->archive.get(), i, nullptr, 0);
            if (!length) throw std::runtime_error("Cannot read a gameplay mod filename");
            std::string name(length, '\0');
            if (mz_zip_reader_get_filename(zip->archive.get(), i, name.data(), length) != length)
                throw std::runtime_error("Cannot read a gameplay mod filename");
            name.pop_back();
            if (!names.insert(std::move(name)).second)
                throw std::runtime_error("Gameplay mod contains duplicate filenames");
        }
        handle = std::move(zip);
    }
    if (error != ModOpenError::Good) throw std::runtime_error("Cannot open an enabled gameplay mod");

    mbedtls_sha256_context hash;
    mbedtls_sha256_init(&hash);
    try {
        if (mbedtls_sha256_starts(&hash, 0)) throw std::runtime_error("Cannot initialize gameplay mod hash");
        auto add = [&](const void* data, size_t size) {
            if (mbedtls_sha256_update(&hash, static_cast<const unsigned char*>(data), size))
                throw std::runtime_error("Cannot calculate gameplay mod hash");
        };
        for (const auto& name : names) {
            bool exists = false;
            const auto bytes = handle->read_file(name, exists);
            if (!exists) throw std::runtime_error("Cannot read an enabled gameplay mod");
            add(name.c_str(), name.size() + 1);
            std::array<unsigned char, 8> length{};
            for (unsigned i = 0; i < length.size(); ++i) length[7-i] = uint64_t(bytes.size()) >> (i*8);
            add(length.data(), length.size());
            add(bytes.data(), bytes.size());
        }
        std::array<unsigned char, 32> bytes;
        if (mbedtls_sha256_finish(&hash, bytes.data())) throw std::runtime_error("Cannot finish gameplay mod hash");
        mbedtls_sha256_free(&hash);
        std::ostringstream out;
        out << std::hex << std::setfill('0');
        for (auto byte : bytes) out << std::setw(2) << unsigned(byte);
        return out.str();
    } catch (...) {
        mbedtls_sha256_free(&hash);
        throw;
    }
}
}
