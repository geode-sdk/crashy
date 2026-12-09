#pragma once
#include <core/PlatformBackend.hpp>
#include <core/CrashHandlerImpl.hpp>
#include <platform/unix/Pipe.hpp>
#include <signal.h>

namespace crashy {

// Used in ExceptionInfo
struct UnixExceptionData {
    int signal;
    ucontext_t* context;
    siginfo_t* info;
};

class UnixBackend : public PlatformBackend {
public:
    void setup() override;
    void installDefaultProviders(CrashHandler& handler) override;

    Result<> install() override;
    Result<void*> enableStackOverflowGuard() override;
    void freeStackOverflowStack(void* stack) override;

    void capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) override;
    void fallbackSink(const CrashReport& report) override;

    /// Returns 0 on failure
    Address findImageBaseForAddress(Address address);

protected:
    Pipe m_pipe;
    std::optional<RawCrash> m_currentCrash;
    std::optional<RawCrash> m_oldCrash;
    struct sigaction m_oldAbort;

    virtual AddressRange getCurrentStackBounds() = 0;

    virtual void handlerThread();
    virtual void signalHandler(int signal, siginfo_t* signalInfo, ucontext_t* vcontext);
    virtual void handleRawCrash(RawCrash& crash);
    virtual void buildRawCrash(RawCrash& crash, int signal, siginfo_t* signalInfo, ucontext_t* context);
    /// Runs as part of buildRawCrash
    virtual void buildRawBacktrace(RawCrash& crash);
    virtual ExceptionKind signalToExceptionKind(int signal, siginfo_t* info, ucontext_t* context);
    virtual bool isStackOverflow(int signal, siginfo_t* info, ucontext_t* context);
    virtual void registerCustomSignals(const struct sigaction* sigaction, struct sigaction* oldSigaction) {}

    virtual Address getPC(ucontext_t* context) = 0;
    virtual Address getSP(ucontext_t* context) = 0;
    virtual Address getFaultAddress(int signal, siginfo_t* signalInfo, ucontext_t* context);

    virtual void captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) = 0;
    virtual void captureException(CrashContext& ctx, const RawCrash& rawCrash);
    virtual void captureRegisters(CrashContext& ctx, const ucontext_t& context) = 0;
    virtual void captureImages(CrashContext& ctx) = 0;
    virtual void captureStack(CrashContext& ctx, const RawCrash& raw, CaptureMode mode, uint8_t skipFrames);
    virtual StackFrame buildStackFrame(CrashContext& ctx, Address pc);

    void terminate(CrashContext& ctx) override;
};


}
