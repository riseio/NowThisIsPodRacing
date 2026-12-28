#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <compressapi.h>
#include <shellapi.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdint>
#include <cwchar>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <cwctype>
#include <span>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Bytes = std::span<const unsigned char>;
constexpr size_t MaximumBytes = 512u * 1024u * 1024u;
struct Failure { std::wstring message; };
void require(bool condition, const wchar_t* message) {
    if (!condition) throw Failure{message};
}
void system_check(bool condition, const wchar_t* message) {
    if (!condition) {
        const DWORD error = GetLastError();
        throw Failure{std::wstring(message) + L" (Windows error " + std::to_wstring(error) + L")."};
    }
}
struct Handle {
    HANDLE value = nullptr;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};
std::wstring unicode(Bytes bytes) {
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), nullptr, 0);
    require(size > 0, L"The portable package contains an invalid filename.");
    std::wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), result.data(), size);
    return result;
}
std::wstring lowercase(std::wstring value) {
    CharLowerBuffW(value.data(), static_cast<DWORD>(value.size()));
    return value;
}
struct Hash {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    Hash() { require(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0,
                    L"Windows could not initialize package verification."); }
    ~Hash() { if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0); }
    std::array<unsigned char, 32> operator()(Bytes bytes) const {
        std::array<unsigned char, 32> result{};
        require(BCryptHash(algorithm, nullptr, 0, const_cast<PUCHAR>(bytes.data()),
            static_cast<ULONG>(bytes.size()), result.data(), static_cast<ULONG>(result.size())) >= 0,
            L"Windows could not verify a portable file.");
        return result;
    }
};
std::wstring hex(Bytes bytes) {
    constexpr wchar_t digits[] = L"0123456789abcdef";
    std::wstring result;
    for (auto byte : bytes) { result += digits[byte >> 4]; result += digits[byte & 15]; }
    return result;
}
struct Reader {
    Bytes remaining;
    Bytes take(size_t count) {
        require(count <= remaining.size(), L"The portable package is truncated. Download it again.");
        auto result = remaining.first(count);
        remaining = remaining.subspan(count);
        return result;
    }
    template<class T> T integer() {
        T result{};
        auto bytes = take(sizeof(T));
        std::memcpy(&result, bytes.data(), sizeof(T));
        return result;
    }
};
struct Entry {
    fs::path path;
    size_t size;
    std::array<unsigned char, 32> digest;
    Bytes compressed;
};
void validate_name(const std::wstring& path) {
    require(!path.empty() && path.front() != L'/' && path.back() != L'/', L"Invalid portable file path.");
    size_t begin = 0;
    while (begin < path.size()) {
        const auto end = path.find(L'/', begin);
        const auto part = path.substr(begin, end == std::wstring::npos ? end : end - begin);
        require(!part.empty() && part != L"." && part != L".." && part.back() != L'.' && part.back() != L' ',
                L"Unsafe portable file path.");
        for (auto ch : part) require(ch >= 32 && std::wstring(L"\\:*?\"<>|").find(ch) == std::wstring::npos,
                                    L"Unsafe portable file path.");
        const auto device = lowercase(part.substr(0, part.find(L'.')));
        require(device != L"con" && device != L"prn" && device != L"aux" && device != L"nul" &&
                device != L"conin$" && device != L"conout$" &&
                !(device.size() == 4 && (device.starts_with(L"com") || device.starts_with(L"lpt")) &&
                  ((device[3] >= L'0' && device[3] <= L'9') || device[3] == L'\u00b9' ||
                   device[3] == L'\u00b2' || device[3] == L'\u00b3')), L"Reserved portable filename.");
        if (end == std::wstring::npos) break;
        begin = end + 1;
    }
}
std::vector<Entry> read_package() {
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(101), RT_RCDATA);
    require(resource != nullptr, L"This launcher has no game payload. Use the packaged portable executable.");
    const size_t size = SizeofResource(module, resource);
    require(size >= 12 && size <= MaximumBytes, L"Invalid portable package size.");
    const auto data = static_cast<const unsigned char*>(LockResource(LoadResource(module, resource)));
    require(data != nullptr, L"Windows could not read the portable package.");
    Reader reader{Bytes(data, size)};
    require(std::memcmp(reader.take(8).data(), "RACPKG01", 8) == 0, L"Unsupported portable package format.");
    const auto count = reader.integer<uint32_t>();
    require(count > 0 && count <= 4096, L"Invalid portable package file count.");
    std::vector<Entry> entries;
    std::set<std::wstring> names;
    size_t total = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const auto length = reader.integer<uint32_t>();
        const auto raw_size = reader.integer<uint64_t>();
        const auto compressed_size = reader.integer<uint64_t>();
        require(length > 0 && length <= 2048 && raw_size <= MaximumBytes - total &&
                compressed_size <= MaximumBytes, L"Invalid portable package entry size.");
        Entry entry{};
        auto digest = reader.take(entry.digest.size());
        std::copy(digest.begin(), digest.end(), entry.digest.begin());
        const auto name = unicode(reader.take(length));
        validate_name(name);
        require(names.insert(lowercase(name)).second, L"Duplicate portable filename.");
        entry.path = name;
        entry.size = static_cast<size_t>(raw_size);
        entry.compressed = reader.take(static_cast<size_t>(compressed_size));
        total += entry.size;
        entries.push_back(std::move(entry));
    }
    require(reader.remaining.empty() && names.contains(L"nowthisispodracing.exe"), L"Incomplete portable package.");
    return entries;
}
void safe_path(const fs::path& root, const fs::path& relative) {
    fs::path current = root;
    auto inspect = [](const fs::path& path) {
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return;
        WIN32_FIND_DATAW data{};
        const HANDLE find = FindFirstFileW(path.c_str(), &data);
        DWORD tag = IO_REPARSE_TAG_SYMLINK;
        if (find != INVALID_HANDLE_VALUE) {tag = data.dwReserved0; FindClose(find);}
        require(!IsReparseTagNameSurrogate(tag), L"The portable runtime contains a redirected path. Move the game to a regular writable folder.");
    };
    inspect(current);
    for (const auto& component : relative) { current /= component; inspect(current); }
}
void write_atomic(const fs::path& root,const fs::path& relative,Bytes bytes) {
    safe_path(root,relative);
    const auto destination=root/relative;
    fs::create_directories(destination.parent_path());
    const auto temporary=fs::path(destination.native()+L".portable-new");
    safe_path(root,temporary.lexically_relative(root));
    if(!DeleteFileW(temporary.c_str()))
        system_check(GetLastError()==ERROR_FILE_NOT_FOUND,L"Cannot remove an interrupted portable file");
    Handle output{CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    system_check(output.value!=INVALID_HANDLE_VALUE,L"Cannot write beside the portable executable. Move it to a writable folder");
    DWORD written=0;
    system_check(WriteFile(output.value,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr) &&
        written==bytes.size() && FlushFileBuffers(output.value),L"Cannot write portable files");
    CloseHandle(output.value);output.value=nullptr;
    system_check(MoveFileExW(temporary.c_str(),destination.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),
        L"Cannot update portable files. Close the game and retry");
}
std::string digest_text(Bytes digest) {
    const auto value=hex(digest);return {value.begin(),value.end()};
}
std::string file_digest(const fs::path& path,const Hash& hash) {
    if(!fs::is_regular_file(path)) return {};
    const auto size=fs::file_size(path);
    if(size>MaximumBytes) return {};
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    std::ifstream input(path,std::ios::binary);
    input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    return input ? digest_text(hash(bytes)) : std::string{};
}
void prepare(const fs::path& root, const std::vector<Entry>& entries, const Hash& hash) {
    safe_path(root, {});
    fs::create_directories(root);
    DECOMPRESSOR_HANDLE decompressor = nullptr;
    system_check(CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &decompressor), L"Cannot open Windows decompressor");
    struct Close { DECOMPRESSOR_HANDLE handle; ~Close() { CloseDecompressor(handle); } } close{decompressor};
    for (const auto& entry : entries) {
        safe_path(root, entry.path);
        const auto destination = root / entry.path;
        std::vector<unsigned char> bytes(entry.size);
        bool current = false;
        if (fs::is_regular_file(destination) && fs::file_size(destination) == entry.size) {
            std::ifstream input(destination, std::ios::binary);
            input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            current = bool(input) && hash(bytes) == entry.digest;
        }
        if (!current) {
            SIZE_T actual = 0;
            if (!bytes.empty()) {
                system_check(Decompress(decompressor, entry.compressed.data(), entry.compressed.size(),
                    bytes.data(), bytes.size(), &actual), L"Cannot unpack the portable game. Download it again if this persists");
            } else {
                require(entry.compressed.empty(), L"Invalid empty portable file.");
            }
            require(actual == entry.size && hash(bytes) == entry.digest, L"A portable file failed verification. Download the executable again.");
            write_atomic(root,entry.path,bytes);
        }
    }
}
std::wstring lowered(std::wstring text) {
    for (auto& c : text) c = static_cast<wchar_t>(std::towlower(c));
    return text;
}
void remove_stale(const fs::path& root, const std::vector<Entry>& entries) {
    std::set<std::wstring> keep;
    for (const auto& entry : entries) keep.insert(lowered(entry.path.lexically_normal().native()));
    std::error_code error;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end;
    for (; !error && it != end; it.increment(error)) {
        const auto relative = it->path().lexically_relative(root);
        if (relative.empty() || relative.begin() == relative.end()) continue;
        const auto top = lowered(relative.begin()->native());
        std::error_code status;
        if (it->is_directory(status)) {
            if (top == L"user" || top == L"bundled-mods") it.disable_recursion_pending();
            continue;
        }
        if (top == L"user" || top == L"bundled-mods" || !it->is_regular_file(status)) continue;
        if (!keep.count(lowered(relative.lexically_normal().native()))) {
            std::error_code removed;
            fs::remove(it->path(), removed);
        }
    }
}
std::wstring quote(const std::wstring& value) {
    std::wstring result = L"\"";
    size_t slashes = 0;
    for (auto ch : value) {
        if (ch == L'\\') { ++slashes; continue; }
        result.append(ch == L'\"' ? slashes * 2 + 1 : slashes, L'\\');
        result += ch; slashes = 0;
    }
    result.append(slashes * 2, L'\\');
    return result + L'\"';
}
std::vector<wchar_t> environment(const fs::path& folder) {
    wchar_t* block = GetEnvironmentStringsW();
    system_check(block != nullptr, L"Cannot read the process environment");
    std::vector<std::wstring> values;
    for (auto p = block; *p; p += std::wcslen(p) + 1) {
        std::wstring value(p);
        const auto key = lowercase(value);
        if (!key.starts_with(L"racer_portable_root=") &&
            !key.starts_with(L"temp=") && !key.starts_with(L"tmp=")) values.push_back(std::move(value));
    }
    FreeEnvironmentStringsW(block);
    values.push_back(L"RACER_PORTABLE_ROOT=" + folder.native());
    values.push_back(L"TEMP=" + (folder / L"user" / L"temp").native());
    values.push_back(L"TMP=" + (folder / L"user" / L"temp").native());
    std::sort(values.begin(), values.end(), [](const auto& a, const auto& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    std::vector<wchar_t> result;
    for (const auto& value : values) { result.insert(result.end(), value.begin(), value.end()); result.push_back(0); }
    result.push_back(0);
    return result;
}
int launch(const fs::path& executable, const fs::path& folder, int argc, wchar_t** argv) {
    auto command = quote(executable.native());
    for (int i = 1; i < argc; ++i) command += L" " + quote(argv[i]);
    auto variables = environment(folder);
    Handle job{CreateJobObjectW(nullptr, nullptr)};
    system_check(job.value != nullptr, L"Cannot create portable game lifetime owner");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    system_check(SetInformationJobObject(job.value, JobObjectExtendedLimitInformation,
        &limits, sizeof(limits)), L"Cannot configure portable game lifetime");
    STARTUPINFOW startup{sizeof(startup)};
    const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output && output != INVALID_HANDLE_VALUE) {
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = output;
        startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    }
    PROCESS_INFORMATION child{};
    system_check(CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE,
        CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED, variables.data(), nullptr, &startup, &child), L"Cannot launch the portable game");
    Handle process{child.hProcess};
    Handle thread{child.hThread};
    if (!AssignProcessToJobObject(job.value, process.value) || ResumeThread(thread.value) == DWORD(-1)) {
        const auto error = GetLastError();
        TerminateProcess(process.value, 1);
        WaitForSingleObject(process.value, INFINITE);
        SetLastError(error);
        system_check(false, L"Cannot start owned portable game");
    }
    system_check(WaitForSingleObject(process.value, INFINITE) == WAIT_OBJECT_0, L"Cannot wait for the portable game");
    DWORD status = 1;
    system_check(GetExitCodeProcess(process.value, &status), L"Cannot read the game exit status");
    return static_cast<int>(status);
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const bool extract_only = argv && argc == 2 && std::wcscmp(argv[1], L"--extract-only") == 0;
    try {
        require(argv != nullptr, L"Cannot read launch arguments.");
        std::wstring module(32768, 0);
        const auto length = GetModuleFileNameW(nullptr, module.data(), static_cast<DWORD>(module.size()));
        require(length > 0 && length < module.size(), L"Cannot locate the portable executable.");
        module.resize(length);
        const fs::path folder = fs::path(module).parent_path();
        Hash hash;
        auto identity = lowercase(folder.native());
        {
            HANDLE directory = CreateFileW(folder.c_str(), FILE_READ_ATTRIBUTES,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            if (directory != INVALID_HANDLE_VALUE) {
                BY_HANDLE_FILE_INFORMATION info{};
                if (GetFileInformationByHandle(directory, &info)) {
                    wchar_t key[64];
                    std::swprintf(key, 64, L"%08lX-%08lX%08lX", info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow);
                    identity = key;
                }
                CloseHandle(directory);
            }
        }
        const auto digest = hash(Bytes(reinterpret_cast<const unsigned char*>(identity.data()), identity.size() * sizeof(wchar_t)));
        const auto mutex_name = L"Local\\RacerPortable-" + hex(digest);
        Handle mutex{CreateMutexW(nullptr, TRUE, mutex_name.c_str())};
        const auto mutex_error = GetLastError();
        system_check(mutex.value != nullptr, L"Cannot lock this portable game folder");
        require(mutex_error != ERROR_ALREADY_EXISTS, L"Racer is already running or being prepared from this folder.");
        const auto entries = read_package();
        const auto data = folder / L"user";
        safe_path(data, {});
        safe_path(data, L"temp");
        fs::create_directories(data / L"temp");
        const auto runtime = data / L"runtime";
        const auto seed_record=data/L"bundled-mods.installed";
        safe_path(data,L"bundled-mods.installed");
        std::map<std::string,std::string> seeded;
        if(fs::is_regular_file(seed_record)) {
            std::ifstream input(seed_record);
            require(bool(input),L"Cannot read bundled mod installation state.");
            for(std::string line;std::getline(input,line);) {
                const auto tab=line.find('\t');
                const auto name=line.substr(0,tab);
                auto digest=tab==std::string::npos ? std::string{} : line.substr(tab+1);
                if(digest.size()!=64 || !std::all_of(digest.begin(),digest.end(),[](char c) {
                    return (c>='0' && c<='9') || (c>='a' && c<='f');
                })) digest.clear();
                if(!name.empty()) seeded[name]=digest;
            }
        }
        bool seeded_changed=false;
        for(const auto& entry:entries) {
            if(entry.path.begin()->native()!=L"bundled-mods") continue;
            const auto name=entry.path.filename().string();
            auto previous=seeded.find(name);
            if(previous!=seeded.end() && previous->second.empty()) {
                safe_path(data,fs::path(L"runtime")/entry.path);
                auto digest=file_digest(runtime/entry.path,hash);
                if(!digest.empty()) {previous->second=std::move(digest);seeded_changed=true;}
            }
        }
        prepare(runtime, entries, hash);
        remove_stale(runtime, entries);
        for(const auto& entry:entries) {
            if(entry.path.begin()->native()!=L"bundled-mods") continue;
            require(std::distance(entry.path.begin(),entry.path.end())==2,
                L"Invalid bundled mod path.");
            const auto relative=fs::path(L"mods")/entry.path.filename();
            const auto seed_name=entry.path.filename().string();
            safe_path(data,relative);
            fs::create_directories(data/L"mods");
            const auto destination=data/relative;
            const auto previous=seeded.find(seed_name);
            const auto next_digest=digest_text(entry.digest);
            if(previous!=seeded.end()) {
                if(previous->second.empty() || previous->second==next_digest ||
                   file_digest(destination,hash)!=previous->second) continue;
            } else if(fs::exists(destination)) {
                seeded[seed_name]={};seeded_changed=true;continue;
            }
            auto mod_entry=entry;mod_entry.path=relative;
            prepare(data,{mod_entry},hash);
            seeded[seed_name]=next_digest;seeded_changed=true;
        }
        if(seeded_changed) {
            std::string record;
            for(const auto& [name,digest]:seeded)
                record+=name+(digest.empty() ? "" : "\t"+digest)+"\n";
            write_atomic(data,L"bundled-mods.installed",Bytes(
                reinterpret_cast<const unsigned char*>(record.data()),record.size()));
        }
        const int result = extract_only ? 0 : launch(runtime / L"NowThisIsPodRacing.exe", folder, argc, argv);
        LocalFree(argv);
        return result;
    } catch (const Failure& error) {
        if (!extract_only) MessageBoxW(nullptr, error.message.c_str(), L"Now This Is Pod Racing", MB_OK | MB_ICONERROR);
    } catch (const std::exception&) {
        constexpr auto message = L"Cannot prepare the portable game. Check available disk space and move the executable to a writable folder.";
        if (!extract_only) MessageBoxW(nullptr, message, L"Now This Is Pod Racing", MB_OK | MB_ICONERROR);
    }
    if (argv) LocalFree(argv);
    return 1;
}
