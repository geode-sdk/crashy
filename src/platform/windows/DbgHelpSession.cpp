#include "DbgHelpSession.hpp"
#include <crashy/util/Memory.hpp>
#include <fmt/format.h>
#include <DbgHelp.h>

using enum std::memory_order;

namespace crashy {

DbgHelpSession::~DbgHelpSession() {
    if (m_state.load(acquire) == State::Initialized) {
        SymCleanup(m_process);
    }
}

Result<> DbgHelpSession::init() {
    // acquire the state
    auto current = m_state.load(acquire);
    while (true) {
        if (current != State::Idle) {
            break; // nothing to initialize
        }

        if (m_state.compare_exchange_strong(current, State::Initializing, acq_rel, acquire)) {
            break; // we are the initializer
        }
    }

    if (current == State::Idle) {
        // previous state was idle, so we are responsible for initializing.
        auto res = this->doInit();
        if (!res) {
            m_error = std::move(res).unwrapErr();
        }

        m_state.store(m_error.has_value() ? State::Failed : State::Initialized, release);
        // unblock all waiters
        m_semaphore.release(1'000'000'000);
    } else if (current == State::Initializing) {
        // synchronize
        m_semaphore.acquire();
    }

    // already initialized or failed, so return based on error
    if (m_error.has_value()) {
        return Err(m_error.value());
    }

    return Ok();
}

void DbgHelpSession::addSymbolPath(asp::fs::Path path) {
    m_symbolPaths.lock()->push_back(std::move(path));
}

Result<> DbgHelpSession::doInit() {
    m_process = GetCurrentProcess();

    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
    if (!SymInitialize(m_process, nullptr, true)) {
        return Err(Error::fromLastOsError("SymInitialize failed"));
    }

    auto fail = [&](Error e) {
        SymCleanup(m_process);
        return Err(std::move(e));
    };

    // static to avoid exhausting stack
    static const size_t BUF_SIZE = 16384;
    static wchar_t buf[BUF_SIZE];
    if (!SymGetSearchPathW(m_process, buf, BUF_SIZE)) {
        // shouldn't happen but just ignore default search paths in this case
        buf[0] = L'\0';
    }

    size_t pos = wcslen(buf);
    {
        auto paths = m_symbolPaths.lock();
        for (auto& p : *paths) {
            auto native = p.native();
            if (pos + native.size() + 1 >= BUF_SIZE) {
                return fail(ErrorKind::SymbolPathTooLong);
            }

            std::copy(native.begin(), native.end(), buf + pos);
            pos += native.size();
            buf[pos++] = L';';
        }
    }
    buf[pos] = L'\0';

    SymSetSearchPathW(m_process, buf);

    return Ok();
}

// TODO: temporary workaround due to wine 11.x having a bug in dbghelp causing it to crash inside SymFromAddr
static BOOL safeSymFromAddr(HANDLE hProcess, DWORD64 Address, PDWORD64 Displacement, PSYMBOL_INFO Symbol) {
    BOOL result = false;
    __try {
        result = SymFromAddr(hProcess, Address, Displacement, Symbol);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // log::warn("SymFromAddr crashed with exception {:x} on address {:x}", GetExceptionCode(), Address);
        result = false;
    }
    return result;
}

typedef union _UNWIND_CODE {
    struct {
        uint8_t CodeOffset;
        uint8_t UnwindOp : 4;
        uint8_t OpInfo   : 4;
    };
    uint16_t FrameOffset;
} UNWIND_CODE, *PUNWIND_CODE;

typedef struct _UNWIND_INFO {
    uint8_t Version       : 3;
    uint8_t Flags         : 5;
    uint8_t SizeOfProlog;
    uint8_t CountOfCodes;
    uint8_t FrameRegister : 4;
    uint8_t FrameOffset   : 4;
    UNWIND_CODE UnwindCode[1];
/*  UNWIND_CODE MoreUnwindCode[((CountOfCodes + 1) & ~1) - 1];
*   union {
*       OPTIONAL ULONG ExceptionHandler;
*       OPTIONAL ULONG FunctionEntry;
*   };
*   OPTIONAL ULONG ExceptionData[]; */
} UNWIND_INFO, *PUNWIND_INFO;

std::optional<DbgHelpSymbol> DbgHelpSession::lookup(Address address) {
    // lazy initialize
    auto initRes = this->init();
    if (!initRes) {
        return std::nullopt;
    }

    alignas(SYMBOL_INFO) static char buffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME * sizeof(TCHAR)];
    auto si = (PSYMBOL_INFO)buffer;
    si->SizeOfStruct = sizeof(SYMBOL_INFO);
    si->MaxNameLen = MAX_SYM_NAME;

    DWORD64 displacement;
    auto result = safeSymFromAddr(m_process, (DWORD64)address, &displacement, si);
    if (!result) {
        return std::nullopt;
    }

    auto entry = SymFunctionTableAccess64(m_process, (DWORD64)address);
    if (entry) {
        auto moduleBase = SymGetModuleBase64(m_process, (DWORD64)address);
        if (moduleBase == 0) {
            return std::nullopt;
        }

        auto runtimeFunction = static_cast<PRUNTIME_FUNCTION>(entry);
        auto unwindInfo = safeRead(reinterpret_cast<PUNWIND_INFO>(moduleBase + runtimeFunction->UnwindInfoAddress));
        if (!unwindInfo) {
            // shouldn't happen but if the runtime function has bad values this might be invalid
            return std::nullopt;
        }

        // This is a chain of unwind info structures, so we traverse back to the first one
        while (unwindInfo->Flags & UNW_FLAG_CHAININFO) {
            runtimeFunction = (PRUNTIME_FUNCTION)&(unwindInfo->UnwindCode[( unwindInfo->CountOfCodes + 1 ) & ~1]);
            unwindInfo = safeRead(reinterpret_cast<PUNWIND_INFO>(moduleBase + runtimeFunction->UnwindInfoAddress));
            if (!unwindInfo) {
                return std::nullopt;
            }
        }

        if (moduleBase + runtimeFunction->BeginAddress != si->Address) {
            // the symbol address is not the same as the function address
            return std::nullopt;
        }
    }

    DbgHelpSymbol symbol{};
    symbol.name = std::string(si->Name, si->NameLen);
    symbol.offset = displacement;

    IMAGEHLP_LINE64 line;
    line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);

    DWORD displacement2;
    if (SymGetLineFromAddr64(m_process, (DWORD64)address, &displacement2, &line)) {
        symbol.file = line.FileName;
        symbol.line = line.LineNumber;
    }

    return symbol;
}

}
