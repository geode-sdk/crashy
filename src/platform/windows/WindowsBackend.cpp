#include "WindowsBackend.hpp"
#include <crashy/builtin/windows/WindowsExceptionClassifier.hpp>
#include "builtin/DbgHelpSymbolizer.hpp"
#include <core/CrashHandlerImpl.hpp>
#include <util/debug.hpp>
#include <asp/iter.hpp>

#include <signal.h>
#include <winnt.h>
#include <tlhelp32.h>

namespace crashy {

static constexpr size_t MAX_FRAMES = 256;

static ExceptionKind convertExceptionKind(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_IN_PAGE_ERROR:
        case EXCEPTION_DATATYPE_MISALIGNMENT:
            return ExceptionKind::AccessViolation;
        case EXCEPTION_BREAKPOINT: return ExceptionKind::Breakpoint;
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
            return ExceptionKind::IllegalInstruction;
        case EXCEPTION_FLT_DENORMAL_OPERAND:
        case EXCEPTION_FLT_INEXACT_RESULT:
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        case EXCEPTION_FLT_INVALID_OPERATION:
        case EXCEPTION_FLT_OVERFLOW:
        case EXCEPTION_FLT_STACK_CHECK:
        case EXCEPTION_FLT_UNDERFLOW:
            return ExceptionKind::FloatingPoint;
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_INT_OVERFLOW:
            return ExceptionKind::Integer;
        case EXCEPTION_STACK_OVERFLOW:
            return ExceptionKind::StackOverflow;
        default: return ExceptionKind::Other;
    }
}

static RawCrash buildRawCrash(
    PCONTEXT context,
    ExceptionKind kind,
    PEXCEPTION_RECORD exception,
    std::string_view detail = "",
    size_t skipFrames = 0
) {
    std::span information{
        exception ? exception->ExceptionInformation : nullptr,
        exception ? exception->NumberParameters : 0
    };

    return RawCrash {
        .kind = kind,
        .nativeCode = exception ? exception->ExceptionCode : 0,
        .nativeSubcode = 0,
        .instructionAddress = (const void*)context->Rip,
        .faultAddress = information.size() > 1 ? (const void*)information[1] : nullptr,
        .nativeContext = context,
        .nativeInfo = exception,
        .exceptionCause = detail,
        .threadId = GetCurrentThreadId(),
        .threadHandle = (uintptr_t)GetCurrentThread(),
        .skipFrames = (uint8_t)skipFrames,
    };
}

static RawCrash buildRawCrash(LPEXCEPTION_POINTERS info) {
    return buildRawCrash(info->ContextRecord, convertExceptionKind(info->ExceptionRecord->ExceptionCode), info->ExceptionRecord);
}

static int sehCapture(EXCEPTION_POINTERS** ptrs, EXCEPTION_POINTERS* ep) {
    *ptrs = ep;
    return EXCEPTION_EXECUTE_HANDLER;
}

static void report(RawCrash rawCrash) {
    auto handler = CrashHandler::Impl::get();
    if (!handler->shouldCatch(rawCrash)) {
        // ignore
        return;
    }

    EXCEPTION_POINTERS* epRecurse = nullptr;
    __try {
        handler->onCrash(rawCrash);
    } __except (sehCapture(&epRecurse, GetExceptionInformation())) {
        // crash handler crashed, try a minimal handler
        auto minimal = buildRawCrash(epRecurse);
        minimal.reentryLevel = 2;

        // we always will handle it but call this just so we can update the state
        handler->shouldCatch(minimal);

        __try {
            handler->onCrash(minimal, &rawCrash);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            // minimal handler crashed, terminate the process
            crashy::breakpointOrDie();
        }
    }
}

static LONG WINAPI exceptionHandler(LPEXCEPTION_POINTERS info) {
    report(buildRawCrash(info));

    // execute next handler
    return EXCEPTION_CONTINUE_SEARCH;
}

[[gnu::always_inline]] static void abortHandlerWithMessage(int sig, std::string_view message) {
    CONTEXT ctx{};
    RtlCaptureContext(&ctx);

    report(buildRawCrash(&ctx, ExceptionKind::Abort, nullptr, message, 1));

    // abort cannot be ignored, so always terminate
    crashy::breakpointOrDie();
}

static void abortHandler(int sig) {
    abortHandlerWithMessage(sig, "abort() was called");
}

static BOOL WINAPI ctrlHandler(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT) {
        TerminateProcess(GetCurrentProcess(), STATUS_CONTROL_C_EXIT);
    }

    return FALSE;
}

void WindowsBackend::setup() {
    m_dbgHelp = std::make_shared<DbgHelpSession>();
}

void WindowsBackend::installDefaultProviders(CrashHandler& handler) {
    handler.addExceptionClassifier(new WindowsExceptionClassifier());
    handler.addSymbolizer(new DbgHelpSymbolizer(m_dbgHelp));
}

std::shared_ptr<DbgHelpSession> WindowsBackend::dbgHelp() const {
    return m_dbgHelp;
}

void WindowsBackend::addUnwindHook(WindowsUnwindHook* hook) {
    m_unwindHooks.push_back(hook);
}

void WindowsBackend::fallbackSink(const CrashReport& report) {
    auto text = report.toString();

    fmt::print(stderr, "Crash report:\n{}\n", text);
    fflush(stderr);

    MessageBoxA(nullptr, text.data(), "Crash!", MB_OK | MB_ICONERROR);
}

static std::string wideToUtf8(const wchar_t* ptr) {
    if (!ptr) return "";
    return asp::fs::Path::fromWide(ptr).string();
}

Result<> WindowsBackend::install() {
    SetUnhandledExceptionFilter(exceptionHandler);

    // some behavior ends up either abort()ing or fastfail()ing, which does not go through seh
    // install manual handlers for it
    _set_invalid_parameter_handler([](const wchar_t* expression_, const wchar_t* function_, const wchar_t* file_, unsigned int line, uintptr_t) {
        auto expression = wideToUtf8(expression_);
        auto function = wideToUtf8(function_);
        auto file = wideToUtf8(file_);

        if (expression.empty() || function.empty() || file.empty()) {
            abortHandlerWithMessage(SIGABRT, "Invalid parameter detected");
        } else {
            abortHandlerWithMessage(SIGABRT, fmt::format("Invalid parameter detected in {} ({}:{}):\n\n{}", function, file, line, expression));
        }
    });

    _set_purecall_handler([] {
        abortHandlerWithMessage(SIGABRT, "Pure virtual function call");
    });

    signal(SIGABRT, abortHandler);
    SetConsoleCtrlHandler(ctrlHandler, TRUE);

    // suppress WER and debug msg my masking out both flags
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    return Ok();
}

void WindowsBackend::capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) {
    auto context = (const CONTEXT*)raw.nativeContext;

    this->captureThreadName(ctx, raw);
    this->captureException(ctx, raw);
    this->captureRegisters(ctx, *context);
    this->captureImages(ctx);
    this->captureStack(ctx, *context, mode, raw.skipFrames);
}

using GetThreadDescription_t = decltype(GetThreadDescription);

void WindowsBackend::captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) {
    auto kbase = GetModuleHandleW(L"kernelbase.dll");
    auto fn = (GetThreadDescription_t*)GetProcAddress(kbase, "GetThreadDescription");

    if (fn) {
        PWSTR name = nullptr;
        auto hr = fn((void*)rawCrash.threadHandle, &name);
        if (SUCCEEDED(hr) && name) {
            ctx.threadName = asp::fs::Path::fromWide(name).string();
            LocalFree(name);

            // it may succeed but still return an empty name
            if (!ctx.threadName.empty()) {
                return;
            }
        }
    }

    // if the name is unavailable, use the thread id as a fallback
    ctx.threadName = fmt::format("Thread {}", rawCrash.threadId);
}

void WindowsBackend::captureException(CrashContext& ctx, const RawCrash& rawCrash) {
    static WindowsExceptionData data;
    data.exc = (const EXCEPTION_RECORD*)rawCrash.nativeInfo;
    data.context = (const CONTEXT*)rawCrash.nativeContext;
    ctx.exception.nativeData = &data;
}

void WindowsBackend::captureRegisters(CrashContext& ctx, const CONTEXT& context) {
    auto reg = [&](std::string_view name, uintptr_t value) {
        ctx.registers.push_back({
            .name = name,
            .value = value,
        });
    };

    reg("RAX", context.Rax);
    reg("RBX", context.Rbx);
    reg("RCX", context.Rcx);
    reg("RDX", context.Rdx);
    reg("RSI", context.Rsi);
    reg("RDI", context.Rdi);
    reg("RSP", context.Rsp);
    reg("RBP", context.Rbp);
    reg("R8", context.R8);
    reg("R9", context.R9);
    reg("R10", context.R10);
    reg("R11", context.R11);
    reg("R12", context.R12);
    reg("R13", context.R13);
    reg("R14", context.R14);
    reg("R15", context.R15);
    reg("RIP", context.Rip);
}

void WindowsBackend::captureImages(CrashContext& ctx) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) {
        crashy::breakpointIfDebug();
        return;
    }

    MODULEENTRY32W me32{};
    me32.dwSize = sizeof(MODULEENTRY32W);

    if (Module32FirstW(snap, &me32)) {
        do {
            ctx.images.push_back(Image {
                .base = (uintptr_t)me32.modBaseAddr,
                .size = me32.modBaseSize,
                .path = asp::fs::Path::fromWide(me32.szExePath),
            });
        } while (Module32NextW(snap, &me32));
    }

    CloseHandle(snap);

    ctx.sortImages();
}

struct CustomUnwindEntry {
    PRUNTIME_FUNCTION fn = nullptr;
    uintptr_t imageBase = 0;
};

static bool virtualUnwind(uintptr_t imageBase, uintptr_t controlPc, PRUNTIME_FUNCTION fn, CONTEXT* ctx) {
    __try {
        void* handlerData = nullptr;
        uintptr_t establisherFrame = 0;

        RtlVirtualUnwind(
            UNW_FLAG_NHANDLER,
            imageBase,
            controlPc,
            fn,
            ctx,
            &handlerData,
            &establisherFrame,
            nullptr
        );

        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T> requires std::is_trivially_copyable_v<T>
static std::optional<T> safeRead(const T* ptr) {
    __try {
        return *(const volatile T*)ptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return std::nullopt;
    }
}

CustomUnwindEntry WindowsBackend::lookupCustomFunction(uintptr_t address) {
    for (auto hook : m_unwindHooks) {
        auto fn = (PRUNTIME_FUNCTION)hook->entry(address);
        if (fn) {
            return { fn, hook->imageBase(address) };
        }
    }

    return {};
}

std::vector<WalkFrame> WindowsBackend::captureRawStack(CrashContext& ctx, const CONTEXT& initial, CaptureMode mode) {
    std::vector<WalkFrame> frames;

    CONTEXT wcx = initial;
    wcx.ContextFlags |= CONTEXT_CONTROL;

    // lookup cache
    UNWIND_HISTORY_TABLE history{};

    ULONG_PTR stackLo, stackHi;
    GetCurrentThreadStackLimits(&stackLo, &stackHi);

    while (frames.size() < MAX_FRAMES) {
        auto pc = wcx.Rip;
        if (pc == 0) break;

        uintptr_t imageBase = 0;
        PRUNTIME_FUNCTION fn = nullptr;

        // Check custom tables
        CustomUnwindEntry custom{};
        if (mode == CaptureMode::Full) {
            custom = this->lookupCustomFunction(pc);
        }

        if (custom.fn) {
            fn = custom.fn;
            imageBase = custom.imageBase;
        } else {
            // fallback to pdata
            fn = RtlLookupFunctionEntry(pc, &imageBase, &history);
        }

        frames.push_back({ pc, imageBase });

        auto oldRsp = wcx.Rsp;
        if (fn) {
            if (!virtualUnwind(imageBase, pc, fn, &wcx)) break;
        } else {
            // leaf function or no unwind info is available
            // try a heuristic by hoping the address is at [rsp], otherwise fail
            auto sp = (uintptr_t*)(wcx.Rsp);
            auto nextPc = safeRead(sp);
            if (!nextPc) break;

            wcx.Rip = *nextPc;
            wcx.Rsp += sizeof(uintptr_t);
        }

        // sanity check?
        if (wcx.Rip == 0 || wcx.Rsp <= oldRsp || wcx.Rsp >= stackHi) {
            break;
        }
    }

    return frames;
}

void WindowsBackend::captureStack(CrashContext& ctx, const CONTEXT& context, CaptureMode mode, uint8_t skipFrames) {
    ctx.frames = asp::iter::from(this->captureRawStack(ctx, context, mode))
        .skip(skipFrames)
        .map([&](const WalkFrame& frame) {
            return this->buildStackFrame(ctx, frame);
        })
        .collect();
}

StackFrame WindowsBackend::buildStackFrame(CrashContext& ctx, const WalkFrame& rawFrame) {
    StackFrame frame{};
    frame.address = rawFrame.pc;
    frame.image = ctx.imageFor(frame.address);
    return frame;
}

std::unique_ptr<PlatformBackend> createPlatformBackend() {
    return std::make_unique<WindowsBackend>();
}

}
