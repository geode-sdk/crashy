#include <crashy/util/Memory.hpp>
#include <crashy/util/Demangle.hpp>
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

size_t Demangler::demangle(const char* mangledName, char* outBuf, size_t outBufSize) const {
    DWORD flags = 0;
    if (m_options.isClass) {
        mangledName += 1; // i know.
        flags = UNDNAME_NO_ARGUMENTS;
    }
    if (m_options.brief) {
        flags |= UNDNAME_NO_ACCESS_SPECIFIERS | UNDNAME_NO_ALLOCATION_MODEL | UNDNAME_NO_THISTYPE | UNDNAME_NO_MS_KEYWORDS | UNDNAME_NO_MEMBER_TYPE | UNDNAME_NO_FUNCTION_RETURNS;
    }

    size_t written = UnDecorateSymbolName(mangledName, outBuf, outBufSize, flags);
    if (written != 0) {
        return written;
    }

    // failed!
    if (m_options.emptyOnFailure) {
        return 0;
    }

    size_t len = std::min(strlen(mangledName), outBufSize);
    std::copy_n(mangledName, len, outBuf);
    return len;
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

std::optional<Address> findFunctionStart(Address instruction, const Image* hintImage) {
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
