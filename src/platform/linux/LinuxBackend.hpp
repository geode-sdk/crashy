#pragma once
#include <core/PlatformBackend.hpp>
#include <platform/unix/UnixBackend.hpp>

namespace crashy {

class LinuxBackend : public UnixBackend {
protected:
    StackBounds getCurrentStackBounds() override;
    Address getPC(ucontext_t* context) override;
    Address getSP(ucontext_t* context) override;
    void captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) override;
    void captureRegisters(CrashContext& ctx, const ucontext_t& context) override;
    void captureImages(CrashContext& ctx) override;
};


}
