#include <util/debug.hpp>
#include <Windows.h>
#include <DbgHelp.h>

namespace crashy {

void die() {
    while (true) {
        TerminateProcess(GetCurrentProcess(), 1);
    }
}

bool isDebuggerAttached() {
    return IsDebuggerPresent();
}

void hang() {
    while (true) {
        SuspendThread(GetCurrentThread());
    }
}

static std::string demangleInner(const char* symbol, bool isClassName) {
    char demangledBuf[1024];

    DWORD flags = 0;
    if (isClassName) {
        symbol += 1; // i know.
        flags = UNDNAME_NO_ARGUMENTS;
    }

    size_t written = UnDecorateSymbolName(symbol, demangledBuf, sizeof(demangledBuf), flags);
    if (written == 0) {
        // return mangled
        return std::string(symbol);
    } else {
        return std::string(demangledBuf, demangledBuf + written);
    }
}

std::string demangleFunction(const char* mangledName) {
    return demangleInner(mangledName, false);
}

std::string demangleClass(const char* mangledName) {
    return demangleInner(mangledName, true);
}

}