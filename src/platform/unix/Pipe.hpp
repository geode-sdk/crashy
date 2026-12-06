#pragma once
#include <unistd.h>
#include <cstdint>
#include <span>

namespace crashy {

class Pipe {
public:
    Pipe();
    ~Pipe();

    Pipe(const Pipe&) = delete;
    Pipe& operator=(const Pipe&) = delete;
    Pipe(Pipe&& other) noexcept;
    Pipe& operator=(Pipe&& other) noexcept;

    int readFd() const;
    int writeFd() const;

    /// Returns the number of bytes written, or 0 if the pipe is closed or input is empty. Blocking.
    size_t write(const void* data, size_t size);
    /// Sends all bytes, returns false on failure. Blocking.
    bool writeAll(const void* data, size_t size);

    bool write(std::span<const uint8_t> data) {
        return this->write(data.data(), data.size());
    }

    /// Returns the number of bytes read, or 0 if the pipe is closed. Blocking.
    size_t read(void* buffer, size_t size);

private:
    int m_fds[2] = {-1, -1};
    void destroy();
};

}
