#include "executable_preload.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <limits>
#endif

namespace racer {
ExecutablePreload::ExecutablePreload() noexcept {
#ifdef _WIN32
    wchar_t path[32768];
    const DWORD length = GetModuleFileNameW(nullptr, path, 32768);
    if (!length || length == 32768) return;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    file_ = file;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 ||
        static_cast<unsigned long long>(size.QuadPart) > std::numeric_limits<SIZE_T>::max()) return;
    size_ = static_cast<unsigned long long>(size.QuadPart);
    mapping_ = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping_) return;
    view_ = MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0);
    if (!view_) return;
    SIZE_T minimum, maximum;
    HANDLE process = GetCurrentProcess();
    if (!GetProcessWorkingSetSize(process, &minimum, &maximum)) return;
    const auto bytes = static_cast<SIZE_T>(size_);
    if (minimum > std::numeric_limits<SIZE_T>::max() - bytes ||
        maximum > std::numeric_limits<SIZE_T>::max() - bytes) return;
    if (!SetProcessWorkingSetSize(process, minimum + bytes, maximum + bytes)) return;
    locked_ = VirtualLock(view_, bytes) != 0;
#endif
}

ExecutablePreload::~ExecutablePreload() {
#ifdef _WIN32
    if (locked_) VirtualUnlock(view_, static_cast<SIZE_T>(size_));
    if (view_) UnmapViewOfFile(view_);
    if (mapping_) CloseHandle(mapping_);
    if (file_) CloseHandle(file_);
#endif
}

bool ExecutablePreload::loaded() const noexcept {
#ifdef _WIN32
    return locked_;
#else
    return true;
#endif
}
}
