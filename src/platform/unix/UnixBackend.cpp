#include "UnixBackend.hpp"
#include <crashy/builtin/unix/DlAddrSymbolizer.hpp>
#include <crashy/builtin/unix/UnixSignalClassifier.hpp>
#include <asp/thread/Thread.hpp>
#include <util/debug.hpp>
#include <util/thread.hpp>
#include <thread>
#include <unwind.h>

namespace crashy {

// scary
static UnixBackend* g_backend;

void UnixBackend::setup() {}

void UnixBackend::installDefaultProviders(CrashHandler& handler) {
    handler.addSymbolizer(new DlAddrSymbolizer());
    handler.addExceptionClassifier(new UnixSignalClassifier());
}

ExceptionKind UnixBackend::signalToExceptionKind(int signal, siginfo_t* info) {
    switch (signal) {
        case SIGSEGV:
        case SIGBUS:
            return ExceptionKind::AccessViolation;

        case SIGFPE: return ExceptionKind::FloatingPoint;
        case SIGILL: return ExceptionKind::IllegalInstruction;
        case SIGTERM: return ExceptionKind::Abort;
        case SIGABRT: return ExceptionKind::Abort;
        case SIGTRAP: return ExceptionKind::Breakpoint;
        default: return ExceptionKind::Other;
    }
}


Address UnixBackend::getFaultAddress(int signal, siginfo_t* signalInfo, ucontext_t* context) {
    if (signalInfo->si_code <= 0) {
        // not a kernel generated signal, no fault address available
        return {};
    }

    if (signal == SIGSEGV || signal == SIGFPE || signal == SIGILL || signal == SIGBUS) {
        return signalInfo->si_addr;
    }

    return {};
}

void UnixBackend::buildRawCrash(RawCrash& crash, int signal, siginfo_t* signalInfo, ucontext_t* context) {
    crash.kind = this->signalToExceptionKind(signal, signalInfo);
    crash.nativeCode = (uint32_t)signal;
    crash.nativeSubcode = signalInfo->si_code;
    crash.instructionAddress = this->getPC(context);
    crash.faultAddress = this->getFaultAddress(signal, signalInfo, context);
    crash.nativeContext = context;
    crash.nativeInfo = signalInfo;
    crash.threadId = getThreadId();
    crash.threadHandle = 0; // TODO: can pthread_self but may be bad on android?
    this->buildRawBacktrace(crash);
}

void UnixBackend::buildRawBacktrace(RawCrash& crash) {
    _Unwind_Backtrace([](_Unwind_Context* ctx, void* arg) {
        auto crash = (RawCrash*)arg;
        if (crash->frameCount >= crash->frames.size()) {
            return _URC_END_OF_STACK;
        }

        int ipBeforeInstruction = 0;
        uintptr_t ip = _Unwind_GetIPInfo(ctx, &ipBeforeInstruction);
        if (ip == 0) {
            return _URC_END_OF_STACK;
        }

        // most frames except the signaling one have their pc pointing to the instruction after call, so decrement
        if (!ipBeforeInstruction) {
            ip--;
        } else {
            // this is the signaling frame, so we know how many to skip
            // TODO: do verify this
            crash->skipFrames = crash->frameCount;
        }

        // i dont know
        crash->frames[crash->frameCount++] = ip;
        return _URC_NO_REASON;
    }, &crash);
}

void UnixBackend::signalHandler(int signal, siginfo_t* signalInfo, ucontext_t* vcontext) {
    RawCrash crash;
    this->buildRawCrash(crash, signal, signalInfo, vcontext);

    auto h = CrashHandler::Impl::get();
    if (!h->shouldCatch(crash)) {
        return;
    }

    // shouldCatch returning means we definitely are the only crash handler currently running,
    // so it's safe to access the shared data slot
    if (m_currentCrash) {
        m_oldCrash = std::move(m_currentCrash);
    }
    m_currentCrash = crash;

    // notify thread
    m_pipe.write("!", 1);

    // our job is done here, forever
    crashy::hang();
}

Result<> UnixBackend::install() {
    CRASHY_ASSERT(!g_backend && "handler backend already installed");
    g_backend = this;

    // one thread handles the first crash, second a potential minimal crash
    for (size_t i = 0; i < 2; i++) {
        std::thread([this] {
            this->handlerThread();
        }).detach();
    }

    struct sigaction action;
    action.sa_sigaction = +[](int signal, siginfo_t* signalInfo, void* vcontext) {
        g_backend->signalHandler(signal, signalInfo, (ucontext_t*)vcontext);
    };
    action.sa_flags = SA_SIGINFO;
    sigemptyset(&action.sa_mask);

    sigaction(SIGSEGV, &action, nullptr);
    sigaction(SIGFPE, &action, nullptr);
    sigaction(SIGILL, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGABRT, &action, &m_oldAbort);
    sigaction(SIGBUS, &action, nullptr);
    sigaction(SIGTRAP, &action, nullptr);

    return Ok();
}

void UnixBackend::handlerThread() {
    asp::_setThreadName("crashy-handler");

    // wait for a crash notification
    char buf;
    m_pipe.read(&buf, 1);

    // we got a crash!
    CRASHY_ASSERT(m_currentCrash);
    auto previousCrash = m_oldCrash ? &m_oldCrash.value() : nullptr;
    CrashHandler::Impl::get()->onCrash(*m_currentCrash, previousCrash);
}

void UnixBackend::capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) {
    auto context = (ucontext_t*)raw.nativeContext;

    this->captureThreadName(ctx, raw);
    this->captureException(ctx, raw);
    this->captureRegisters(ctx, *context);
    this->captureImages(ctx);
    this->captureStack(ctx, raw, mode, raw.skipFrames);
}

void UnixBackend::captureException(CrashContext& ctx, const RawCrash& rawCrash) {
    static UnixExceptionData data;
    data.signal = rawCrash.nativeCode;
    data.context = (ucontext_t*)rawCrash.nativeContext;
    data.info = (siginfo_t*)rawCrash.nativeInfo;
    ctx.exception.nativeData = &data;
}

void UnixBackend::captureStack(CrashContext& ctx, const RawCrash& raw, CaptureMode mode, uint8_t skipFrames) {
    ctx.frames = asp::iter::from(raw.frames)
        .take(raw.frameCount)
        .skip(skipFrames)
        .map([&](Address pc) {
            return this->buildStackFrame(ctx, pc);
        })
        .collect();
}

StackFrame UnixBackend::buildStackFrame(CrashContext& ctx, Address pc) {
    StackFrame frame{};
    frame.address = pc;
    frame.image = ctx.imageFor(pc);
    return frame;
}

void UnixBackend::fallbackSink(const CrashReport& report) {
    fmt::println(stderr, "crashy: no sinks registered, printing report to stderr");
    auto text = report.toString();
    fmt::println(stderr, "{}", text);
    fflush(stderr);
}

void UnixBackend::terminate(CrashContext& ctx) {
    // if this was an abort, call the previous handler, otherwise just exit immediately
    // this means that if other interceptors are active (like hwasan), they will get to handle the crash as well
    // if none are active, the program will simply exit
    if (ctx.exception.nativeCode == SIGABRT && (m_oldAbort.sa_sigaction || m_oldAbort.sa_handler)) {
        // unblock the signal just in case
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGABRT);
        pthread_sigmask(SIG_UNBLOCK, &set, nullptr);

        sigaction(SIGABRT, &m_oldAbort, nullptr);
        raise(SIGABRT);
    }

    std::_Exit(EXIT_FAILURE);
}

}
