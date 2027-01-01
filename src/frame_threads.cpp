#include "frame_threads.hpp"
#ifdef __linux__
#include <SDL_system.h>
#include <sys/resource.h>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include "ultramodern/ultramodern.hpp"

namespace racer::frame_threads {
namespace {
using Clock = std::chrono::steady_clock;

struct FrameThread {
    std::string_view name;
    int nice;
    size_t count = 1;
};
constexpr std::array frame_threads{
    FrameThread{"RT64 Present", -15},
    FrameThread{"Timer Thread", -15},
    FrameThread{"VI Thread", -15},
    FrameThread{"SP Task Thread", -10},
    FrameThread{"[Game] MAIN", -10},
    FrameThread{"Gfx Thread", -10},
    FrameThread{"RT64 Workload", -10},
    FrameThread{"RT64 Completion", -10, 3},
    FrameThread{"RT64 Texture", -10},
};

constexpr size_t expected = [] {
    size_t total = 0;
    for (const FrameThread& thread : frame_threads) total += thread.count;
    return total;
}();

struct Running {
    int id;
    size_t entry;
};

std::vector<Running> find_threads() {
    std::array<std::vector<int>, frame_threads.size()> ids;
    std::error_code error;
    for (std::filesystem::directory_iterator task{"/proc/self/task", error}, end; !error && task != end; task.increment(error)) {
        std::ifstream file{task->path() / "comm"};
        std::string name;
        std::getline(file, name);
        for (size_t entry = 0; entry < frame_threads.size(); ++entry)
            if (frame_threads[entry].name == name && ids[entry].size() < frame_threads[entry].count)
                ids[entry].push_back(std::stoi(task->path().filename().string()));
    }
    std::vector<Running> found;
    for (size_t entry = 0; entry < frame_threads.size(); ++entry)
        for (const int id : ids[entry]) found.push_back({id, entry});
    return found;
}

int nice_of(int id) {
    errno = 0;
    const int nice = getpriority(PRIO_PROCESS, id_t(id));
    return errno ? 0 : nice;
}

constexpr auto retry_after = std::chrono::seconds(21);
constexpr int attempts = 3;
constexpr auto search_after = std::chrono::seconds(1);
constexpr int searches = 60;
std::thread worker;
std::atomic<bool> working = false;
bool complete = false;
int refusals = 0, searched = 0;
Clock::time_point next_attempt{};

void raise_threads() {
    size_t raised = 0;
    const auto threads = find_threads();
    for (const Running& thread : threads) {
        const int nice = frame_threads[thread.entry].nice;
        if (nice_of(thread.id) > nice) SDL_LinuxSetThreadPriority(thread.id, nice);
        raised += nice_of(thread.id) <= nice;
    }
    const bool refused = raised < threads.size();
    refusals += refused;
    ++searched;
    complete = raised == expected || refusals == attempts || searched == searches;
    next_attempt = Clock::now() + (refused ? retry_after : search_after);
    working = false;
}
}

void update() {
    if (!ultramodern::is_game_running()) return;
    const auto now = Clock::now();
    if (!working && !complete && now >= next_attempt) {
        if (worker.joinable()) worker.join();
        working = true;
        worker = std::thread(raise_threads);
    }
}

void shutdown() {
    if (worker.joinable()) worker.join();
}
}
#else
namespace racer::frame_threads {
void update() {}
void shutdown() {}
}
#endif
