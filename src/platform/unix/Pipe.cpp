#include "Pipe.hpp"
#include <util/debug.hpp>
#include <fcntl.h>

namespace crashy {

Pipe::Pipe() {
    CRASHY_ASSERT(pipe(m_fds) == 0);

    fcntl(m_fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(m_fds[1], F_SETFD, FD_CLOEXEC);
}

Pipe::~Pipe() {
    this->destroy();
}

Pipe::Pipe(Pipe&& other) noexcept {
    *this = std::move(other);
}

Pipe& Pipe::operator=(Pipe&& other) noexcept {
    if (this != &other) {
        this->destroy();
        m_fds[0] = other.m_fds[0];
        m_fds[1] = other.m_fds[1];
        other.m_fds[0] = -1;
        other.m_fds[1] = -1;
    }
    return *this;
}

int Pipe::readFd() const {
    return m_fds[0];
}

int Pipe::writeFd() const {
    return m_fds[1];
}

size_t Pipe::write(const void* data, size_t size) {
    ssize_t written = ::write(m_fds[1], data, size);
    if (written < 0) {
        return 0;
    }
    return (size_t)written;
}

bool Pipe::writeAll(const void* data, size_t size) {
    size_t totalWritten = 0;
    while (totalWritten < size) {
        ssize_t written = ::write(m_fds[1], (const char*)data + totalWritten, size - totalWritten);
        if (written <= 0) {
            return false;
        }
        totalWritten += (size_t)written;
    }
    return true;
}

size_t Pipe::read(void* buffer, size_t size) {
    ssize_t readBytes = ::read(m_fds[0], buffer, size);
    if (readBytes < 0) {
        return 0;
    }
    return (size_t)readBytes;
}

void Pipe::destroy() {
    if (m_fds[0] != -1) close(m_fds[0]);
    if (m_fds[1] != -1) close(m_fds[1]);
    m_fds[0] = -1;
    m_fds[1] = -1;
}

}
