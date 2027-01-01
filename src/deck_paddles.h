#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>

namespace racer::deck_paddles {
bool decode(const uint8_t *report, size_t size, unsigned &paddles);

class Reader {
public:
    ~Reader();
    bool open(const std::filesystem::path &sys = "/sys/class/hidraw", const std::filesystem::path &dev = "/dev");
    bool poll(const std::function<void(unsigned, bool)> &change);
    void release(const std::function<void(unsigned, bool)> &change);
    void close();
    bool is_open() const { return file >= 0; }
private:
    void apply(unsigned now, const std::function<void(unsigned, bool)> &change);
    int file = -1;
    unsigned held = 0;
};

void update();
}
