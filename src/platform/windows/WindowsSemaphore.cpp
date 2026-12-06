#include "WindowsSemaphore.hpp"
#include <Windows.h>
#include <utility>

namespace crashy {

WindowsSemaphore::WindowsSemaphore() {
    m_handle = CreateSemaphoreW(nullptr, 0, LONG_MAX, nullptr);
}

WindowsSemaphore::~WindowsSemaphore() {
    if (m_handle) {
        CloseHandle(m_handle);
    }
}

WindowsSemaphore::WindowsSemaphore(WindowsSemaphore&& other) noexcept {
    *this = std::move(other);
}

WindowsSemaphore& WindowsSemaphore::operator=(WindowsSemaphore&& other) noexcept {
    if (this != &other) {
        if (m_handle) {
            CloseHandle(m_handle);
        }
        m_handle = other.m_handle;
        other.m_handle = nullptr;
    }
    return *this;
}

void WindowsSemaphore::release(size_t count) {
    ReleaseSemaphore(m_handle, (LONG)count, nullptr);
}

void WindowsSemaphore::acquire() {
    WaitForSingleObject(m_handle, INFINITE);
}

}
