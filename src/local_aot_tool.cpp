#include "local_aot_tool.hpp"
#include <chrono>
#include <stdexcept>
#include <string_view>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace racer::local_aot {
namespace {
bool own_setting(std::string_view name) {
    for (const auto* key : {"PATH", "ZIG_GLOBAL_CACHE_DIR", "ZIG_LOCAL_CACHE_DIR", "ZIG_LIB_DIR", "TMP", "TEMP", "TMPDIR",
            "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "LIBRARY_PATH", "COMPILER_PATH", "LD_PRELOAD", "LD_AUDIT",
            "LD_LIBRARY_PATH"})
        if (name == key) return true;
    return false;
}
#ifdef _WIN32
struct Handle {
    HANDLE value = nullptr;
    Handle(HANDLE handle = nullptr) : value(handle == INVALID_HANDLE_VALUE ? nullptr : handle) {}
    Handle(const Handle&) = delete;
    ~Handle() { if (value) CloseHandle(value); }
    operator HANDLE() const { return value; }
};
std::wstring wide(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end())).wstring();
}
std::wstring quote(const std::wstring& argument) {
    std::wstring result = L"\"";
    size_t slashes = 0;
    for (const wchar_t letter : argument) {
        if (letter == L'\\') { ++slashes; continue; }
        result.append(slashes * (letter == L'"' ? 2 : 1), L'\\');
        slashes = 0;
        if (letter == L'"') result += L'\\';
        result += letter;
    }
    result.append(slashes * 2, L'\\');
    return result + L'"';
}
std::wstring environment(const std::wstring& folder) {
    std::wstring result;
    wchar_t* inherited = GetEnvironmentStringsW();
    if (!inherited) throw std::runtime_error("Cannot read the environment");
    for (const wchar_t* item = inherited; *item; item += wcslen(item) + 1) {
        std::string name;
        for (const wchar_t* letter = item; *letter && *letter != L'='; ++letter)
            name += char(*letter >= L'a' && *letter <= L'z' ? *letter - L'a' + L'A' : *letter);
        if (!own_setting(name)) (result += item) += L'\0';
    }
    FreeEnvironmentStringsW(inherited);
    for (const auto* entry : {L"ZIG_GLOBAL_CACHE_DIR=", L"ZIG_LOCAL_CACHE_DIR=", L"TMP=", L"TEMP="})
        ((result += entry) += folder + L"\\temporary") += L'\0';
    return (result += L"PATH=") += std::wstring(2, L'\0');
}
#else
void owner_ended(int) {
    kill(-getpgrp(), SIGKILL);
    _exit(126);
}
pid_t start_owned(char* const arguments[], char* const environment[], const char* folder, int log) {
    const pid_t owner = getpid(), supervisor = fork();
    if (supervisor < 0) return -1;
    if (!supervisor) {
        struct sigaction action{};
        action.sa_handler = owner_ended;
        sigemptyset(&action.sa_mask);
        sigset_t signals;
        sigemptyset(&signals);
        sigaddset(&signals, SIGTERM);
        if (setpgid(0, 0) || sigaction(SIGTERM, &action, nullptr) || sigprocmask(SIG_UNBLOCK, &signals, nullptr) ||
            prctl(PR_SET_PDEATHSIG, SIGTERM)) _exit(126);
        if (getppid() != owner) owner_ended(SIGTERM);
        setpriority(PRIO_PROCESS, 0, 10);
        const pid_t tool = fork();
        if (tool < 0) _exit(126);
        if (!tool) {
            action.sa_handler = SIG_DFL;
            if (sigaction(SIGTERM, &action, nullptr) || chdir(folder) || dup2(log, STDOUT_FILENO) < 0 ||
                dup2(log, STDERR_FILENO) < 0) _exit(126);
            execve(arguments[0], arguments, environment);
            _exit(127);
        }
        int status = 0;
        while (waitpid(tool, &status, 0) < 0) if (errno != EINTR) _exit(126);
        _exit(WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status));
    }
    setpgid(supervisor, supervisor);
    return supervisor;
}
#endif
}

std::filesystem::path long_path(const std::filesystem::path& path) {
#ifdef _WIN32
    auto text = std::filesystem::absolute(path).make_preferred().wstring();
    if (!text.starts_with(L"\\\\?\\")) text = text.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + text.substr(2) : L"\\\\?\\" + text;
    return text;
#else
    return path;
#endif
}

#ifdef _WIN32
int run_tool(const std::vector<std::string>& arguments, const std::filesystem::path& folder,
    const std::filesystem::path& log, const std::function<bool()>& stopped) {
    std::wstring command;
    for (const auto& argument : arguments) (command += command.empty() ? L"" : L" ") += quote(wide(argument));
    SECURITY_ATTRIBUTES inherited{sizeof(inherited), nullptr, TRUE};
    const Handle output = CreateFileW(long_path(log).c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherited, CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    const Handle job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!output || !job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
        throw std::runtime_error("Cannot prepare to run " + arguments[0]);
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<unsigned char> storage(size);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = output;
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    HANDLE handles[] = {output};
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size) ||
        !UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles),
            nullptr, nullptr)) throw std::runtime_error("Cannot prepare to run " + arguments[0]);
    auto variables = environment(folder.wstring());
    PROCESS_INFORMATION information{};
    const bool started = CreateProcessW(long_path(wide(arguments[0])).c_str(), command.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT |
        BELOW_NORMAL_PRIORITY_CLASS, variables.data(), folder.c_str(), &startup.StartupInfo, &information);
    const auto error = GetLastError();
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!started) throw std::runtime_error("Cannot run " + arguments[0] + " (Windows error " + std::to_string(error) + ")");
    const Handle process = information.hProcess, thread = information.hThread;
    if (!AssignProcessToJobObject(job, process)) {
        TerminateProcess(process, 1);
        throw std::runtime_error("Cannot supervise " + arguments[0]);
    }
    ResumeThread(thread);
    while (WaitForSingleObject(process, 50) == WAIT_TIMEOUT) {
        if (!stopped()) continue;
        TerminateJobObject(job, 1);
        WaitForSingleObject(process, 5000);
        return -1;
    }
    DWORD code = 1;
    GetExitCodeProcess(process, &code);
    return code == 0 ? 0 : 1;
}
#else
int run_tool(const std::vector<std::string>& arguments, const std::filesystem::path& folder,
    const std::filesystem::path& log, const std::function<bool()>& stopped) {
    std::vector<std::string> variables{"PATH="};
    for (char** entry = environ; *entry; ++entry) {
        const std::string_view value(*entry);
        if (!own_setting(value.substr(0, value.find('=')))) variables.emplace_back(value);
    }
    for (const auto* entry : {"ZIG_GLOBAL_CACHE_DIR=", "ZIG_LOCAL_CACHE_DIR=", "TMPDIR="})
        variables.push_back(entry + (folder / "temporary").string());
    const auto pointers = [](const std::vector<std::string>& texts) {
        std::vector<char*> result;
        for (const auto& text : texts) result.push_back(const_cast<char*>(text.c_str()));
        result.push_back(nullptr);
        return result;
    };
    const int output = open(log.c_str(), O_CREAT | O_WRONLY | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (output < 0) throw std::runtime_error("Cannot write " + log.string());
    const pid_t child = start_owned(pointers(arguments).data(), pointers(variables).data(), folder.c_str(), output);
    close(output);
    if (child < 0) throw std::runtime_error("Cannot run " + arguments[0]);
    int status = 0;
    bool ended = false;
    for (;;) {
        const pid_t result = waitpid(child, &status, ended ? 0 : WNOHANG);
        if (result == child) break;
        if (result < 0 && errno != EINTR) throw std::runtime_error("Cannot wait for " + arguments[0]);
        if (!ended && stopped()) {
            kill(-child, SIGKILL);
            kill(child, SIGKILL);
            ended = true;
        } else if (!ended) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return ended ? -1 : WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
#endif
}
