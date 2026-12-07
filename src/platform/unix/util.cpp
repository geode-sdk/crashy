#include <crashy/util/Function.hpp>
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

static std::string demangleInner(const char* symbol, bool isClassName) {
    char demangledBuf[1024];
    size_t demangledSize = sizeof(demangledBuf);

    int status = 0;
    abi::__cxa_demangle(symbol, demangledBuf, &demangledSize, &status);

    if (status != 0) {
        // return mangled
        return symbol;
    } else {
        return {demangledBuf, demangledSize};
    }
}

std::string demangleFunction(const char* mangledName) {
    return demangleInner(mangledName, false);
}

std::string demangleClass(const char* mangledName) {
    return demangleInner(mangledName, true);
}

// Currently unsupported
std::optional<Address> findFunctionStart(Address instruction) {
    return std::nullopt;
}

}