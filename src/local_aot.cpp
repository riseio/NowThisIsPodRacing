#include "local_aot.hpp"
#include "local_aot_flags.hpp"
#include "local_aot_image.hpp"
#include "local_aot_tool.hpp"
#include "local_aot_bindings.hpp"
#include "librecomp/game.hpp"
#include "librecomp/rsp.hpp"
#include "ultramodern/ultramodern.hpp"
#include <mbedtls/sha256.h>
#include <miniz/miniz.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <stdexcept>
#include <thread>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
extern "C" const unsigned char _binary_bundle_zip_start[], _binary_bundle_zip_end[];
#endif

void register_racer_game();
extern "C" uint32_t builtin_base_event_index;

namespace racer::local_aot {
namespace fs = std::filesystem;
namespace {
struct Stopped {};
RacerAotModule loaded{};
std::mutex status_mutex;
Status current;
std::atomic_bool cancelled = false;

bool stopped() { return cancelled.load() || ultramodern::is_quitting(); }
void check() { if (stopped()) throw Stopped{}; }

void report(std::string stage, uint32_t total = 0) {
    {
        std::lock_guard lock(status_mutex);
        const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - current.started;
        current.stage = std::move(stage);
        current.completed = 0;
        current.total = total;
    }
    show_page(true);
}
void advance(uint32_t completed) {
    {
        std::lock_guard lock(status_mutex);
        current.completed = completed;
    }
    show_page(true);
}

std::string utf8(const fs::path& path) {
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}
std::vector<uint8_t> read(const fs::path& file) {
    std::ifstream stream(long_path(file), std::ios::binary);
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(stream), {}};
    if (!stream) throw std::runtime_error("Cannot read " + utf8(file));
    return bytes;
}
void write(const fs::path& file, std::span<const uint8_t> bytes) {
    std::ofstream stream(long_path(file), std::ios::binary | std::ios::trunc);
    stream.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    stream.close();
    if (!stream) throw std::runtime_error("Cannot write " + utf8(file));
}
void remove_folder(const fs::path& folder) {
    std::error_code error;
    for (int attempt = 0; attempt < 20; ++attempt) {
        fs::remove_all(long_path(folder), error);
        if (!error) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    throw std::runtime_error("Cannot remove " + utf8(folder) + ": " + error.message());
}

std::span<const uint8_t> bundle() {
#ifdef _WIN32
    const auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(104), MAKEINTRESOURCEW(10));
    const auto memory = resource ? LoadResource(nullptr, resource) : nullptr;
    if (!memory) throw std::runtime_error("This copy of the game is damaged. Download it again.");
    return {static_cast<const uint8_t*>(LockResource(memory)), SizeofResource(nullptr, resource)};
#else
    return {_binary_bundle_zip_start, _binary_bundle_zip_end};
#endif
}
void extract(const fs::path& destination) {
    const auto bytes = bundle();
    mz_zip_archive archive{};
    if (!mz_zip_reader_init_mem(&archive, bytes.data(), bytes.size(), 0))
        throw std::runtime_error("This copy of the game is damaged. Download it again.");
    struct Close { mz_zip_archive& archive; ~Close() { mz_zip_reader_end(&archive); } } close{archive};
    const auto count = mz_zip_reader_get_num_files(&archive);
    report("Unpacking the compiler", count);
    std::set<fs::path> folders;
    for (mz_uint i = 0; i < count; ++i) {
        check();
        mz_zip_archive_file_stat entry{};
        size_t size = 0;
        if (!mz_zip_reader_file_stat(&archive, i, &entry)) throw std::runtime_error("Cannot unpack the compiler");
        const std::string name = entry.m_filename;
        const fs::path relative{std::u8string(name.begin(), name.end())};
        if (relative.has_root_path() || std::find(relative.begin(), relative.end(), "..") != relative.end())
            throw std::runtime_error("Cannot unpack the compiler");
        const auto path = destination / relative;
        if (folders.insert(path.parent_path()).second) fs::create_directories(long_path(path.parent_path()));
        const std::unique_ptr<void, decltype(&mz_free)> data(mz_zip_reader_extract_to_heap(&archive, i, &size, 0), mz_free);
        if (!data && entry.m_uncomp_size) throw std::runtime_error("Cannot unpack the compiler");
        write(path, {static_cast<const uint8_t*>(data.get()), size});
#ifndef _WIN32
        if (name == "compiler/zig" || name.starts_with("generators/"))
            fs::permissions(path, fs::perms::owner_exec, fs::perm_options::add);
#endif
        if (i % 50 == 0) advance(i);
    }
}

struct Job {
    std::vector<std::string> arguments;
    uint64_t weight = 0;
};
void run(const Job& job, const fs::path& folder, const std::string& name, const std::function<bool()>& stop) {
    const auto log = folder / (name + ".log");
    const int code = run_tool(job.arguments, folder, log, stop);
    if (code < 0) throw Stopped{};
    if (!code) return;
    auto text = read(log);
    text.resize(std::min<size_t>(text.size(), 4000));
    throw std::runtime_error("The compiler stopped unexpectedly (" + name + "). The log has the details.");
}
void run_all(std::vector<Job> jobs, const fs::path& folder) {
    std::vector<size_t> order(jobs.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return jobs[a].weight > jobs[b].weight; });
    std::atomic_size_t next = 0;
    std::atomic_uint32_t completed = 0;
    std::atomic_bool failed = false;
    std::mutex failure_mutex;
    std::exception_ptr failure;
    {
        std::vector<std::jthread> workers;
        const size_t count = std::clamp<size_t>(std::thread::hardware_concurrency(), 2, 13) - 1;
        for (size_t worker = 0; worker < std::min(count, jobs.size()); ++worker) workers.emplace_back([&] {
            for (size_t at; (at = next++) < order.size();) try {
                run(jobs[order[at]], folder, "part-" + std::to_string(order[at]), [&] { return failed.load() || stopped(); });
                advance(++completed);
            } catch (...) {
                std::lock_guard lock(failure_mutex);
                if (!failed.exchange(true)) failure = std::current_exception();
                return;
            }
        });
    }
    if (failure) std::rethrow_exception(failure);
}

void compile(const fs::path& tools, const fs::path& folder, std::span<const uint8_t> rom) {
#ifdef _WIN32
    const std::string suffix = ".exe";
#else
    const std::string suffix;
#endif
    report("Reading your ROM");
    for (const auto* name : {"cpu.toml", "patches.toml", "rsp.toml", "racer.us.rev0.syms.toml", "racer.us.rev0.datasyms.toml",
            "imports.h", "imports.c", "tables.cpp", "module.cpp"}) write(folder / name, read(tools / name));
    for (const auto* name : {"cpu", "patches", "temporary"}) fs::create_directories(long_path(folder / name));
    write(folder / "input.z64", rom);
    write(folder / "patches.elf", complete_image(read(tools / "patches.recipe"), rom));
    const auto generator = [&](const char* name) { return utf8(tools / "generators" / (name + suffix)); };
    run({{generator("N64Recomp"), "./cpu.toml"}}, folder, "cpu", stopped);
    run({{generator("N64Recomp"), "./patches.toml"}}, folder, "patches", stopped);
    run({{generator("RSPRecomp"), "./rsp.toml"}}, folder, "rsp", stopped);
    fs::remove(long_path(folder / "input.z64"));
    fs::remove(long_path(folder / "patches.elf"));

    std::vector<std::string> sources;
    for (const std::string part : {"patches", "cpu"}) {
        const size_t begin = sources.size();
        for (const auto& entry : fs::directory_iterator(long_path(folder / part))) {
            const auto name = entry.path().filename().string();
            if (name.starts_with("funcs_") && name.ends_with(".c")) sources.push_back(part + "/" + name);
        }
        if (sources.size() == begin) throw std::runtime_error("The recompiler produced no code");
        std::sort(sources.begin() + begin, sources.end());
    }
    sources.insert(sources.end(), {"imports.c", "tables.cpp", "module.cpp", "aspMain.cpp"});
    const auto compiler = utf8(tools / "compiler" / ("zig" + suffix));
    const std::vector<std::string> link{compiler, "cc", "-target", flags::target};
    std::vector<Job> jobs;
    std::vector<std::string> objects;
    for (const auto& source : sources) {
        const bool c = source.ends_with(".c");
        const auto part = std::to_string(jobs.size());
        Job job{{compiler, c ? "cc" : "c++", "-target", flags::target, "-I", utf8(tools / "include"), "-I", "."}};
        job.arguments.insert(job.arguments.end(), flags::compile.begin(), flags::compile.end());
        if (c) job.arguments.insert(job.arguments.end(), {"-std=c17", "-include", "imports.h"});
        else job.arguments.insert(job.arguments.end(), {"-std=c++20", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics"});
        if (source.starts_with("patches/")) job.arguments.insert(job.arguments.end(), {"-include", "cpu/funcs.h"});
        objects.push_back("part-" + part + ".o");
        job.arguments.insert(job.arguments.end(), {"-DRACER_PART=" + part, "-c", source, "-o", objects.back()});
        job.weight = fs::file_size(long_path(folder / source)) * (source == "aspMain.cpp" ? 20 : 1);
        jobs.push_back(std::move(job));
    }
    const std::string_view empty = "int racer_empty;\n";
    write(folder / "empty.c", {reinterpret_cast<const uint8_t*>(empty.data()), empty.size()});
    jobs.push_back({link, UINT64_MAX});
    jobs.back().arguments.insert(jobs.back().arguments.end(), flags::link.begin(), flags::link.end());
    jobs.back().arguments.insert(jobs.back().arguments.end(), {"empty.c", "-o", std::string("empty-") + flags::library});
    report("Compiling the game", uint32_t(jobs.size()));
    run_all(std::move(jobs), folder);

    report("Finishing");
    Job last{link};
    last.arguments.insert(last.arguments.end(), flags::link.begin(), flags::link.end());
#ifndef _WIN32
    last.arguments.push_back("-Wl,--no-undefined");
#endif
    last.arguments.insert(last.arguments.end(), objects.begin(), objects.end());
    last.arguments.insert(last.arguments.end(), {"-o", flags::library});
    run(last, folder, "link", stopped);
}

std::string checksum(const fs::path& file) {
    const auto bytes = read(file);
    std::array<unsigned char, 32> digest{};
    if (mbedtls_sha256(bytes.data(), bytes.size(), digest.data(), 0)) throw std::runtime_error("Cannot check " + utf8(file));
    std::string result = std::string(module_identity) + " " + std::to_string(bytes.size()) + " ";
    for (const auto byte : digest) {
        constexpr char letters[] = "0123456789abcdef";
        result += letters[byte >> 4];
        result += letters[byte & 15];
    }
    return result;
}

const RacerAotHost& host() {
    static const RacerAotHost value{
        .version = RACER_AOT_VERSION,
        .context_size = sizeof(recomp_context),
        .section_entry_size = sizeof(SectionTableEntry),
        .function_count = host_function_count,
        .identity = module_identity,
        .functions = host_functions,
        .rsp_dmem = dmem,
        .rsp_reciprocals = rspReciprocals,
        .rsp_inverse_roots = rspInverseSquareRoots,
        .section_addresses = &section_addresses,
        .base_event_index = &builtin_base_event_index,
        .read_rounding = [] { return get_cop1_cs(); },
        .write_rounding = [](uint32_t mode) { set_cop1_cs(mode); },
        .cvt_w_s = [](float number) { return do_cvt_w_s(number); },
        .cvt_w_d = [](double number) { return do_cvt_w_d(number); },
        .cvt_l_s = [](float number) { return do_cvt_l_s(number); },
        .cvt_l_d = [](double number) { return do_cvt_l_d(number); },
    };
    return value;
}
bool load(const fs::path& file) {
#ifdef _WIN32
    const HMODULE library = LoadLibraryExW(long_path(file).c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) {
        return false;
    }
    const auto initialize = reinterpret_cast<RacerAotInitialize>(GetProcAddress(library, "racer_module_initialize"));
#else
    void* library = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!library) {
        return false;
    }
    const auto initialize = reinterpret_cast<RacerAotInitialize>(dlsym(library, "racer_module_initialize"));
#endif
    RacerAotModule candidate{};
    if (initialize && initialize(&host(), &candidate)) {
        loaded = candidate;
        return true;
    }
#ifdef _WIN32
    FreeLibrary(library);
#else
    dlclose(library);
#endif
    return false;
}

void remove_other_versions(const fs::path& folder) {
    std::error_code error;
    std::vector<fs::path> old;
    for (const auto& entry : fs::directory_iterator(folder.parent_path(), error)) {
        const auto name = entry.path().filename().string();
        if (entry.path().filename() != folder.filename() && name.size() == 16 &&
            name.find_first_not_of("0123456789abcdef") == std::string::npos) old.push_back(entry.path());
    }
    for (const auto& path : old) fs::remove_all(long_path(path), error);
}

void prepare_module() {
    const auto rom = recomp::get_rom();
    const auto folder = fs::absolute(recomp::get_config_path()) / "cache" / "game" / std::string(module_identity, 16);
    const auto library = folder / flags::library, receipt = folder / "receipt.txt";
    const auto tools = folder / "tools", work = folder / "work";
    fs::create_directories(long_path(folder));
    remove_folder(tools);
    remove_folder(work);
    if (fs::is_regular_file(long_path(library)) && fs::is_regular_file(long_path(receipt))) {
        const auto saved = read(receipt);
        if (std::string(saved.begin(), saved.end()) == checksum(library) && load(library)) return;
    }
    {
        std::lock_guard lock(status_mutex);
        current = {.active = true, .started = std::chrono::steady_clock::now()};
    }
    struct Cleanup {
        const fs::path &tools, &work;
        ~Cleanup() {
            try { remove_folder(tools); remove_folder(work); }
            catch (const std::exception& error) {  }
        }
    } cleanup{tools, work};
    constexpr uintmax_t needed = 700u << 20;
    if (fs::space(folder).available < needed)
        throw std::runtime_error("There is not enough free space. The first start needs 700 MB for a moment.");
    fs::remove(long_path(receipt));
    fs::create_directories(long_path(tools));
    fs::create_directories(long_path(work));
    extract(tools);
    compile(tools, work, rom);
    check();
    fs::rename(long_path(work / flags::library), long_path(library));
    if (!load(library)) throw std::runtime_error("The compiled game could not be loaded. Your antivirus may have blocked it.");
    const auto identity = checksum(library);
    write(receipt, {reinterpret_cast<const uint8_t*>(identity.data()), identity.size()});
    remove_other_versions(folder);
}
}

const RacerAotModule& module() {
    if (!loaded.entrypoint) throw std::logic_error("The game module is not loaded");
    return loaded;
}
Status status() {
    std::lock_guard lock(status_mutex);
    return current;
}
void cancel() {
    cancelled = true;
    std::lock_guard lock(status_mutex);
    current.cancelling = current.active;
}
void dismiss_error() {
    std::lock_guard lock(status_mutex);
    current = {};
}

bool prepare() {
    cancelled = false;
    const auto started = std::chrono::steady_clock::now();
    std::string error;
    try {
        if (!loaded.entrypoint) {
            prepare_module();
            register_racer_game();
        }
        const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - started;
    } catch (const Stopped&) {
    } catch (const std::exception& failure) {
        error = failure.what();
    }
    {
        std::lock_guard lock(status_mutex);
        current = {};
        current.error = error;
    }
    show_page(!error.empty());
    return loaded.entrypoint != nullptr;
}
}
