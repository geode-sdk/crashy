#include <crashy/util/Memory.hpp>
#include <platform/windows/WindowsBackend.hpp>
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

bool safeRead(Address address, void* buf, size_t bufSize) noexcept {
    __try {
        volatile uint8_t* src = address.ptr<volatile uint8_t>();
        volatile uint8_t* dst = (volatile uint8_t*)buf;
        for (size_t i = 0; i < bufSize; i++) {
            dst[i] = src[i];
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::optional<Address> findFunctionStart(Address instruction) {
    UnwindFunctionStart start{};
    UNWIND_HISTORY_TABLE history{};

    if (auto backend = WindowsBackend::get()) {
        // use windows backend with custom unwind hooks
        start = backend->lookupFunction(instruction, history, true);
    }

    // fallback to RtlLookupFunctionEntry
    if (!start.fn) {
        DWORD64 imageBase = 0;
        auto fn = RtlLookupFunctionEntry(instruction.value, &imageBase, &history);
        start = { fn, imageBase };
    }

    if (!start.fn) {
        return std::nullopt;
    }

    auto beginAddress = start.imageBase + start.fn->BeginAddress;
    return beginAddress;
}

}
