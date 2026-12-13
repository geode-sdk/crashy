#include <crashy/util/Function.hpp>
#include <crashy/util/Demangle.hpp>
#include <util/debug.hpp>
#include <cxxabi.h>
#include <unistd.h>
#include <csignal>
#include <cstring>
#include <cstdlib>

namespace crashy {

void die() {
    kill(getpid(), SIGKILL);
    _exit(1);
}

bool isDebuggerAttached() {
    return false; // TODO
}

void hang() {
    while (true) {
        pause();
    }
}

size_t Demangler::demangle(const char* mangledName, char* outBuf, size_t outBufSize) const {
    int status = 0;

    // __cxa_demangle strictly requires a malloc'd buffer, so we can't immediately write into outBuf
    auto ptr = abi::__cxa_demangle(mangledName, nullptr, nullptr, &status);

    if (status != 0) {
        // failed!
        if (m_options.emptyOnFailure) {
            return 0;
        }

        // copy mangled name
        auto mangledSize = strlen(mangledName);
        auto toCopy = std::min(mangledSize, outBufSize);
        std::strncpy(outBuf, mangledName, toCopy);
        return toCopy;
    }

    // success
    auto len = strlen(ptr);
    auto toCopy = std::min(len, outBufSize);
    std::strncpy(outBuf, ptr, toCopy);
    free(ptr);
    return toCopy;
}

}