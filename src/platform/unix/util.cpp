#include <crashy/util/Function.hpp>
#include <crashy/util/Demangle.hpp>
#include <util/debug.hpp>
#include <cxxabi.h>
#include <unistd.h>
#include <signal.h>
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

    size_t outSize = 0;
    abi::__cxa_demangle(mangledName, outBuf, &outSize, &status);

    if (status == 0) {
        return outSize;
    }

    // failed!
    if (m_options.emptyOnFailure) {
        return 0;
    }

    size_t len = std::min(strlen(mangledName), outBufSize);
    std::copy_n(mangledName, len, outBuf);
    return len;
}

// Currently unsupported
std::optional<Address> findFunctionStart(Address instruction) {
    return std::nullopt;
}

}