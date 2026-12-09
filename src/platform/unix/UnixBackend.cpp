#include "UnixBackend.hpp"
#include <crashy/builtin/unix/DlAddrSymbolizer.hpp>
#include <crashy/builtin/unix/UnixSignalClassifier.hpp>
#include <asp/thread/Thread.hpp>
#include <util/debug.hpp>
#include <util/thread.hpp>
#include <thread>
#include <sys/mman.h>
#include <unwind.h>
#include <dlfcn.h>

namespace crashy {

// 128 kb stack, should be plenty
// this is mmaped so actual ram usage is very little, better to allocate too much than too little
static constexpr size_t ALT_STACK_SIZE = 128 * 1024;

// scary
static UnixBackend* g_backend;
static thread_local AddressRange g_stackBounds;

void UnixBackend::setup() {}

void UnixBackend::installDefaultProviders(CrashHandler& handler) {
    handler.addSymbolizer(new DlAddrSymbolizer());
    handler.addExceptionClassifier(new UnixSignalClassifier());
}

bool UnixBackend::isStackOverflow(int signal, siginfo_t* info, ucontext_t* context) {
    if (signal != SIGSEGV) return false;
    // if we don't have cached stack values, this thread never enabled the stack overflow guard
    if (!g_stackBounds) return false;

    // kind of arbitrary
    constexpr size_t HEADROOM = 65536;

    auto sp = this->getSP(context);
    Address addr = info->si_addr;

    // check if stack pointer is outside the stack or very close to the lower boundary
    if (sp < g_stackBounds.low) return true;
    if (sp.distance(g_stackBounds.low) > HEADROOM) return false;

    return addr <= sp;
}

ExceptionKind UnixBackend::signalToExceptionKind(int signal, siginfo_t* info, ucontext_t* context) {
    if (this->isStackOverflow(signal, info, context)) {
        return ExceptionKind::StackOverflow;
    }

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
    crash.kind = this->signalToExceptionKind(signal, signalInfo, context);
    crash.nativeCode = (uint32_t)signal;
    crash.nativeSubcode = signalInfo->si_code;
    crash.instructionAddress = this->getPC(context);
    crash.faultAddress = this->getFaultAddress(signal, signalInfo, context);
    crash.nativeContext = context;
    crash.nativeInfo = signalInfo;
    crash.threadId = getThreadId();
    crash.threadHandle = getThreadHandle();
    this->buildRawBacktrace(crash);
}

void UnixBackend::buildRawBacktrace(RawCrash& crash) {
    _Unwind_Backtrace([](_Unwind_Context* ctx, void* arg) {
        auto crash = (RawCrash*)arg;
        if (crash->frameCount >= crash->frames.size()) {
            crash->framesOverflow = true;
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

        crash->frames[crash->frameCount++] = ip;
        return _URC_NO_REASON;
    }, &crash);
}

void UnixBackend::handleRawCrash(RawCrash& crash) {
    auto h = CrashHandler::Impl::get();
    if (!h->shouldCatch(crash)) {
        std::_Exit(EXIT_FAILURE);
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

void UnixBackend::signalHandler(int signal, siginfo_t* signalInfo, ucontext_t* vcontext) {
    RawCrash crash{};
    this->buildRawCrash(crash, signal, signalInfo, vcontext);
    this->handleRawCrash(crash);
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

    struct sigaction action{};
    action.sa_sigaction = +[](int signal, siginfo_t* signalInfo, void* vcontext) {
        g_backend->signalHandler(signal, signalInfo, (ucontext_t*)vcontext);
    };
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);

    sigaction(SIGSEGV, &action, nullptr);
    sigaction(SIGFPE, &action, nullptr);
    sigaction(SIGILL, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGABRT, &action, &m_oldAbort);
    sigaction(SIGBUS, &action, nullptr);
    sigaction(SIGTRAP, &action, nullptr);
    this->registerCustomSignals(&action, nullptr);

    return Ok();
}

Result<void*> UnixBackend::enableStackOverflowGuard() {
    // create an alternate sig stack

    void* mem = mmap(nullptr, ALT_STACK_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) {
        return Err(Error::format(ErrorKind::Other, "Failed to allocate alternate stack: {}", strerror(errno)));
    }

    stack_t ss{};
    ss.ss_sp = mem;
    ss.ss_flags = 0;
    ss.ss_size = ALT_STACK_SIZE;

    sigaltstack(&ss, nullptr);

    g_stackBounds = this->getCurrentStackBounds();

    return Ok(mem);
}

void UnixBackend::freeStackOverflowStack(void* stack) {
    sigaltstack(nullptr, nullptr);
    munmap(stack, ALT_STACK_SIZE);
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
    if (!ctx.images.initialized()) {
        this->captureImages(ctx);
    }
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
    if (raw.framesOverflow) {
        ctx.stackTruncation = StackTruncation::TooManyFrames;
    }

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

Address UnixBackend::findImageBaseForAddress(Address address) {
    Dl_info info{};
    if (!dladdr(address.ptr(), &info) || !info.dli_fbase) {
        return {};
    }

    return Address{info.dli_fbase};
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
