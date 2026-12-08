#pragma once
#include <core/PlatformBackend.hpp>
#include <platform/unix/UnixBackend.hpp>

namespace crashy {

class AppleBackend : public UnixBackend {
public:
    static AppleBackend* get();

    /// Returns rvas of all functions
    std::vector<Address> const& getFunctionStarts(Address imageBase);

protected:
    std::unordered_map<Address, std::vector<Address>> m_functionStarts;

    StackBounds getCurrentStackBounds() override;
    Address getPC(ucontext_t* context) override;
    Address getSP(ucontext_t* context) override;
    void buildRawBacktrace(RawCrash& crash) override;
    void captureStack(CrashContext& ctx, const RawCrash& raw, CaptureMode mode, uint8_t skipFrames) override;
    void buildRawCrash(RawCrash& crash, int signal, siginfo_t* signalInfo, ucontext_t* context) override;
    void captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) override;
    void captureRegisters(CrashContext& ctx, const ucontext_t& context) override;
    void captureImages(CrashContext& ctx) override;

    ExceptionKind signalToExceptionKind(int signal, siginfo_t* info, ucontext_t* context) override;
    void triggerCrash(UserException info) override;


    std::vector<Address> initFunctionStarts(Address imageBase);
};


}
