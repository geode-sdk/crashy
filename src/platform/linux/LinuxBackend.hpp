#pragma once
#include <core/PlatformBackend.hpp>
#include <platform/unix/UnixBackend.hpp>

namespace crashy {

static const int USER_SIGNAL = SIGRTMIN + 4;

class LinuxBackend : public UnixBackend {
protected:
    AddressRange getCurrentStackBounds() override;
    Address getPC(ucontext_t* context) override;
    Address getSP(ucontext_t* context) override;
    void buildRawCrash(RawCrash& crash, int signal, siginfo_t* signalInfo, ucontext_t* context) override;
    void captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) override;
    void captureRegisters(CrashContext& ctx, const ucontext_t& context) override;
    void captureImages(CrashContext& ctx) override;

    void registerCustomSignals(const struct sigaction* sigaction, struct sigaction* oldSigaction) override;
    ExceptionKind signalToExceptionKind(int signal, siginfo_t* info, ucontext_t* context) override;
    void triggerCrash(UserException info) override;
};


}
