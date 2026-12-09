#include "WindowsBackend.hpp"
#include <crashy/builtin/windows/WindowsExceptionClassifier.hpp>
#include <crashy/builtin/windows/DbgHelpSymbolizer.hpp>
#include <crashy/builtin/windows/PEExportSymbolizer.hpp>
#include <crashy/util/Platform.hpp>
#include <crashy/util/Memory.hpp>
#include <core/CrashHandlerImpl.hpp>
#include <util/debug.hpp>
#include <util/thread.hpp>
#include <asp/iter.hpp>
#include <asp/fs.hpp>
#include <asp/thread/Thread.hpp>

#include <signal.h>
#include <winternl.h>
#include <winnt.h>
#include <tlhelp32.h>

namespace crashy {

// 32 kb stack, should be plenty since we do little work in the exception func
static constexpr size_t ALT_STACK_SIZE = 32 * 1024;
static constexpr size_t MAX_FRAMES = 256;

// scary
static WindowsBackend* g_backend;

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
        case CPP_EXCEPTION_NUMBER:
            return ExceptionKind::CppException;
        default: return ExceptionKind::Other;
    }
}

static Address getFaultAddress(DWORD code, std::span<const ULONG_PTR> information) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_IN_PAGE_ERROR: {
            if (information.size() >= 2) {
                return information[1];
            }
        } break;
    }

    return {};
}

using GetCurrentThreadStackLimits_t = decltype(GetCurrentThreadStackLimits);

static AddressRange getStackBounds() {
    auto func = (GetCurrentThreadStackLimits_t*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentThreadStackLimits");
    if (func) {
        ULONG_PTR low, high;
        func(&low, &high);
        return AddressRange(low, high);
    }

    // On windows versions before 8, this function is unavailable so read from teb

    auto tib = (NT_TIB*)NtCurrentTeb();
    Address high = tib->StackBase;

    // Read DeallocationStack field which is undocumented
#ifdef CRASHY_ARCH_X64
    size_t offset = 0x1478;
#else
    size_t offset = 0xe0c;
#endif
    Address low = *(Address*)((uintptr_t)tib + offset);

    return AddressRange(low, high);
}

static void buildRawCrash(
    RawCrash& crash,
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

    crash.kind = kind;
    crash.nativeCode = exception ? exception->ExceptionCode : 0;
    crash.nativeSubcode = 0;
    crash.instructionAddress = context->Rip;
    crash.faultAddress = getFaultAddress(crash.nativeCode, information);
    crash.nativeContext = context;
    crash.nativeInfo = exception;
    crash.exceptionCause = detail;
    crash.threadId = getThreadId();
    crash.threadHandle = getThreadHandle();
    crash.skipFrames = (uint8_t)skipFrames;
    crash.stackBounds = getStackBounds();
}

static void buildRawCrash(RawCrash& crash, LPEXCEPTION_POINTERS info) {
    buildRawCrash(crash, info->ContextRecord, convertExceptionKind(info->ExceptionRecord->ExceptionCode), info->ExceptionRecord);
}

static void buildRawCrash(RawCrash& crash, PCONTEXT context, UserException& info, size_t skipFrames = 0) {
    buildRawCrash(crash, context, ExceptionKind::User, nullptr, "", skipFrames);
    crash.userExceptionInfo = &info;
}

static int sehCapture(EXCEPTION_POINTERS** ptrs, EXCEPTION_POINTERS* ep) {
    *ptrs = ep;
    return EXCEPTION_EXECUTE_HANDLER;
}

static bool isShuttingDown() {
    using Shutdown_t = BOOL(*)();
    auto func = (Shutdown_t)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlDllShutdownInProgress");

    return func && func();
}

static std::pair<HMODULE, InlineString<MAX_PATH>> getModuleFromAddress(Address address) {
    // this is mostly useful for things like geode, where multiple dlls are loaded that use arc
    // the vtable will be in the same module that created this pollable, so use the vtable ptr
    HMODULE module;

    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)address.ptr(), &module)) {
        char path[MAX_PATH];
        if (GetModuleFileNameA(module, path, MAX_PATH)) {
            return { module, path };
        }
    }

    return {};
}

// crashes in static dtor are very unsafe and often the handler doesn't get to properly run,
// instead print a message that should always be seen
//
// the code here is very cursed, but allocating in this case often just terminates the program instantly,
// so we perform a zero-allocation file creation with some details
static void printCrash(RawCrash& crash) {
    wchar_t path[MAX_PATH];
    DWORD n = GetCurrentDirectoryW(MAX_PATH, path);

    wsprintfW(path + n, L"\\crashy-shutdown-crash.log");
    auto file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    auto [module, moduleName] = getModuleFromAddress(crash.instructionAddress);

    char buf[512];
    auto writemsg = [&]<typename... Args>(const char* fmt, Args... args) {
        int msglen = wsprintfA(buf, fmt, args...);
        DWORD w;
        WriteFile(file, buf, msglen, &w, nullptr);
    };

    writemsg(
        "crashy fatal error during shutdown, kind=%d, code=%08lx rip=%p fault=%p\n",
        (int)crash.kind, crash.nativeCode, crash.instructionAddress.ptr(), crash.faultAddress.ptr()
    );
    if (module) {
        writemsg("module base=%p name=%s\n", module, moduleName.c_str());
    } else {
        writemsg("module unavailable!\n");
    }
}

void WindowsBackend::report(RawCrash& rawCrash) {
    auto handler = CrashHandler::Impl::get();
    if (!handler->shouldCatch(rawCrash)) {
        // ignore
        return;
    }

    // if a crash happens in static destruction (during dll shutdown), our threads likely have already been killed,
    // so we need to handle this fault inline
    if (isShuttingDown()) {
        printCrash(rawCrash);
        return handler->onCrash(rawCrash);
    }

    if (m_currentCrash) {
        m_oldCrash = std::move(m_currentCrash);
    }
    m_currentCrash = rawCrash;

    // notify thread
    m_semaphore.release();

    // our job is done here
    crashy::hang();
}

static LONG WINAPI exceptionHandler(LPEXCEPTION_POINTERS info) {
    // avoid stack allocation
    static thread_local RawCrash crash{};
    buildRawCrash(crash, info);
    g_backend->report(crash);

    // execute next handler
    return EXCEPTION_CONTINUE_SEARCH;
}

[[gnu::always_inline]] static void abortHandlerWithMessage(int sig, std::string_view message) {
    CONTEXT ctx{};
    RtlCaptureContext(&ctx);

    RawCrash crash{};
    buildRawCrash(crash, &ctx, ExceptionKind::Abort, nullptr, message, 1);
    g_backend->report(crash);

    // abort cannot be ignored, so always terminate
    crashy::breakpointOrDie();
}

void WindowsBackend::triggerCrash(UserException info) {
    CONTEXT ctx{};
    RtlCaptureContext(&ctx);

    RawCrash crash{};
    buildRawCrash(crash, &ctx, info, 1);
    g_backend->report(crash);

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

WindowsBackend* WindowsBackend::get() {
    auto handler = CrashHandler::Impl::get();
    if (!handler) return nullptr;

    return static_cast<WindowsBackend*>(handler->m_backend.get());
}

void WindowsBackend::setup() {
    m_dbgHelp = std::make_shared<DbgHelpSession>();
}

void WindowsBackend::installDefaultProviders(CrashHandler& handler) {
    handler.addExceptionClassifier(new WindowsExceptionClassifier());
    handler.addSymbolizer(new DbgHelpSymbolizer(m_dbgHelp));
    handler.addSymbolizer(new PEExportSymbolizer());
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

static LONG WINAPI stackOverflowHandler(LPEXCEPTION_POINTERS info) {
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_STACK_OVERFLOW) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    // redirect to regular handler
    return exceptionHandler(info);
}

Result<> WindowsBackend::install() {
    CRASHY_ASSERT(!g_backend && "handler backend already installed");
    g_backend = this;

    // one thread handles the first crash, second a potential minimal crash
    for (size_t i = 0; i < 2; i++) {
        std::thread([this] {
            this->handlerThread();
        }).detach();
    }

    SetUnhandledExceptionFilter(exceptionHandler);
    AddVectoredExceptionHandler(1, stackOverflowHandler);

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

Result<void*> WindowsBackend::enableStackOverflowGuard() {
    ULONG size = ALT_STACK_SIZE;
    SetThreadStackGuarantee(&size);
    return Ok(nullptr);
}

// nothing to free
void WindowsBackend::freeStackOverflowStack(void* stack) {}

void WindowsBackend::handlerThread() {
    asp::_setThreadName("crashy-handler");

    // wait for a crash notification
    m_semaphore.acquire();

    // we got a crash!
    CRASHY_ASSERT(m_currentCrash);
    auto previousCrash = m_oldCrash ? &m_oldCrash.value() : nullptr;
    CrashHandler::Impl::get()->onCrash(*m_currentCrash, previousCrash);
}

void WindowsBackend::capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) {
    auto context = (const CONTEXT*)raw.nativeContext;

    this->captureThreadName(ctx, raw);
    this->captureException(ctx, raw);
    this->captureRegisters(ctx, *context);
    this->captureImages(ctx);
    this->captureStack(ctx, raw.stackBounds, *context, mode, raw.skipFrames);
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
    using enum RegisterName;
    auto reg = [&](RegisterName name, uintptr_t value) {
        ctx.registers.push_back({
            .name = name,
            .value = value,
        });
    };

    reg(Rax, context.Rax);
    reg(Rbx, context.Rbx);
    reg(Rcx, context.Rcx);
    reg(Rdx, context.Rdx);
    reg(Rsi, context.Rsi);
    reg(Rdi, context.Rdi);
    reg(Rsp, context.Rsp);
    reg(Rbp, context.Rbp);
    reg(R8, context.R8);
    reg(R9, context.R9);
    reg(R10, context.R10);
    reg(R11, context.R11);
    reg(R12, context.R12);
    reg(R13, context.R13);
    reg(R14, context.R14);
    reg(R15, context.R15);
    reg(Rip, context.Rip);
    reg(Rflags, context.EFlags);
}

void WindowsBackend::captureImages(CrashContext& ctx) {
    if (ctx.images.initialized()) {
        return;
    }

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) {
        ctx.addProcessingError(fmt::format("Failed to create th32 snapshot: {}", GetLastError()));
        ctx.setImages({});
        crashy::breakpointIfDebug();
        return;
    }

    MODULEENTRY32W me32{};
    me32.dwSize = sizeof(MODULEENTRY32W);

    std::vector<Image> images;

    if (Module32FirstW(snap, &me32)) {
        do {
            images.push_back(Image {
                .base = Address{me32.modBaseAddr},
                .size = me32.modBaseSize,
                .name = asp::fs::Path::fromWide(me32.szExePath).string(),
            });
        } while (Module32NextW(snap, &me32));
    }

    CloseHandle(snap);

    ctx.setImages(std::move(images));
}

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

UnwindFunctionStart WindowsBackend::lookupCustomFunction(Address address) {
    for (auto hook : m_unwindHooks) {
        auto fn = (PRUNTIME_FUNCTION)hook->entry(address);
        if (fn) {
            return { fn, hook->imageBase(address) };
        }
    }

    return {};
}

UnwindFunctionStart WindowsBackend::lookupFunction(Address pc, UNWIND_HISTORY_TABLE& history, bool checkCustomTables) {
    // Check custom tables
    if (checkCustomTables) {
        auto custom = this->lookupCustomFunction(pc);
        if (custom.fn) {
            return custom;
        }
    }

    // fallback to pdata
    DWORD64 imageBase = 0;
    auto fn = RtlLookupFunctionEntry(pc, &imageBase, &history);
    return { fn, imageBase };
}

std::vector<WalkFrame> WindowsBackend::captureRawStack(CrashContext& ctx, const AddressRange& stackBounds, const CONTEXT& initial, CaptureMode mode) {
    std::vector<WalkFrame> frames;

    CONTEXT wcx = initial;
    wcx.ContextFlags |= CONTEXT_CONTROL;

    // lookup cache
    UNWIND_HISTORY_TABLE history{};

    while (true) {
        auto pc = wcx.Rip;
        if (pc == 0) {
            // end of stack
            break;
        }

        auto [fn, imageBase] = this->lookupFunction(pc, history, mode == CaptureMode::Full);

        if (frames.size() < MAX_FRAMES) {
            frames.push_back({ pc, imageBase });
        } else {
            // truncate
            ctx.stackTruncation = StackTruncation::TooManyFrames;
            break;
        }

        auto oldRsp = wcx.Rsp;
        if (fn) {
            if (!virtualUnwind(imageBase, pc, fn, &wcx)) {
                ctx.stackTruncation = StackTruncation::UnwindFailure;
                break;
            }
        } else {
            // leaf function or no unwind info is available
            // try a heuristic by hoping the address is at [rsp], otherwise fail
            auto sp = (uintptr_t*)(wcx.Rsp);
            auto nextPc = safeRead(sp);
            if (!nextPc) {
                ctx.stackTruncation = StackTruncation::UnwindFailure;
                break;
            }

            wcx.Rip = *nextPc;
            wcx.Rsp += sizeof(uintptr_t);
        }

        // sanity checks
        if (wcx.Rsp <= oldRsp || wcx.Rsp > stackBounds.high.value) {
            ctx.stackTruncation = StackTruncation::UnwindFailure;
            break;
        }

        if (wcx.Rsp == stackBounds.high.value) {
            // not sure if possible but treat as graceful exit
            break;
        }
    }

    return frames;
}

void WindowsBackend::captureStack(CrashContext& ctx, const AddressRange& stackBounds, const CONTEXT& context, CaptureMode mode, uint8_t skipFrames) {
    ctx.frames = asp::iter::from(this->captureRawStack(ctx, stackBounds, context, mode))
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
