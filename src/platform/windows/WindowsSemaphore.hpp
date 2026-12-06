#pragma once

namespace crashy {

class WindowsSemaphore {
public:
    WindowsSemaphore();
    ~WindowsSemaphore();

    WindowsSemaphore(const WindowsSemaphore&) = delete;
    WindowsSemaphore& operator=(const WindowsSemaphore&) = delete;
    WindowsSemaphore(WindowsSemaphore&& other) noexcept;
    WindowsSemaphore& operator=(WindowsSemaphore&& other) noexcept;

    void* handle() const;

    void release(size_t count = 1);
    void acquire();

private:
    void* m_handle;
};

}
