#include "deck_paddles.h"
#ifdef __linux__
#include <cerrno>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <string>
#include <unistd.h>
#include <vector>
#endif

namespace racer::deck_paddles {
bool decode(const uint8_t *report, size_t size, unsigned &paddles) {
    if (size < 16 || report[0] != 1 || report[1] != 0 || report[2] != 9) return false;
    paddles = ((report[13] >> 2) & 1) | (((report[13] >> 1) & 1) << 1) | ((report[10] & 1) << 2) | ((report[9] >> 7) << 3);
    return true;
}

void Reader::apply(unsigned now, const std::function<void(unsigned, bool)> &change) {
    const unsigned changed = held ^ now;
    held = now;
    for (unsigned paddle = 0; paddle < 4; ++paddle)
        if ((changed >> paddle) & 1) change(paddle, (now >> paddle) & 1);
}

void Reader::release(const std::function<void(unsigned, bool)> &change) { apply(0, change); }

#ifdef __linux__
Reader::~Reader() { close(); }

void Reader::close() {
    if (file >= 0) ::close(file);
    file = -1;
}

bool Reader::open(const std::filesystem::path &sys, const std::filesystem::path &dev) {
    close();
    std::error_code error;
    for (std::filesystem::directory_iterator node(sys, error), end; !error && node != end; node.increment(error)) {
        std::ifstream event(node->path() / "device/uevent");
        std::string line;
        bool deck = false;
        while (std::getline(event, line)) deck |= line == "HID_ID=0003:000028DE:00001205";
        if (!deck) continue;
        std::ifstream descriptor(node->path() / "device/report_descriptor", std::ios::binary);
        char page[3]{};
        if (!descriptor.read(page, 3) || page[0] != 0x06 || uint8_t(page[1]) != 0xFF || uint8_t(page[2]) != 0xFF) continue;
        file = ::open((dev / node->path().filename()).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (file >= 0) return true;
    }
    return false;
}

bool Reader::poll(const std::function<void(unsigned, bool)> &change) {
    if (file < 0) return false;
    for (int count = 0; count < 128; ++count) {
        uint8_t report[64];
        const ssize_t size = ::read(file, report, sizeof(report));
        if (size > 0) {
            unsigned now;
            if (decode(report, size_t(size), now)) apply(now, change);
        }
        else if (size < 0 && errno == EINTR) continue;
        else if (size < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
        else {
            release(change);
            close();
            return false;
        }
    }
    return true;
}
#else
Reader::~Reader() = default;
void Reader::close() {}
bool Reader::open(const std::filesystem::path &, const std::filesystem::path &) { return false; }
bool Reader::poll(const std::function<void(unsigned, bool)> &) { return false; }
#endif
}
