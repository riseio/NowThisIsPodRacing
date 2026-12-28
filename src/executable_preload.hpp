#pragma once

namespace racer {
class ExecutablePreload {
public:
    ExecutablePreload() noexcept;
    ~ExecutablePreload();
    ExecutablePreload(const ExecutablePreload&) = delete;
    ExecutablePreload& operator=(const ExecutablePreload&) = delete;
    bool loaded() const noexcept;
private:
    void* file_ = nullptr;
    void* mapping_ = nullptr;
    void* view_ = nullptr;
    unsigned long long size_ = 0;
    bool locked_ = false;
};
}
