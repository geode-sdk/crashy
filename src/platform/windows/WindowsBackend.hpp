#pragma once
#include <core/PlatformBackend.hpp>
#include "DbgHelpSession.hpp"

#include <Windows.h>

namespace crashy {

struct CustomUnwindEntry;

struct WalkFrame {
    uintptr_t pc;
    uintptr_t imageBase;
};

// Used in ExceptionInfo
struct WindowsExceptionData {
    /// Note: unlike context this is nullable and may not exist for aborts
    const EXCEPTION_RECORD* exc;
    const CONTEXT* context;

    auto parameters() const {
        return std::span{
            exc ? exc->ExceptionInformation : nullptr,
            exc ? exc->NumberParameters : 0
        };
    }
};

class WindowsBackend final : public PlatformBackend {
public:
    void setup() override;
    void installDefaultProviders(CrashHandler& handler) override;

    Result<> install() override;

    void capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) override;
    void fallbackSink(const CrashReport& report) override;

    std::shared_ptr<DbgHelpSession> dbgHelp() const;
    void addUnwindHook(WindowsUnwindHook* hook);

private:
    std::shared_ptr<DbgHelpSession> m_dbgHelp;
    std::vector<WindowsUnwindHook*> m_unwindHooks;

    void captureThreadName(CrashContext& ctx, const RawCrash& rawCrash);
    void captureException(CrashContext& ctx, const RawCrash& rawCrash);
    void captureRegisters(CrashContext& ctx, const CONTEXT& context);
    void captureImages(CrashContext& ctx);
    void captureStack(CrashContext& ctx, const CONTEXT& context, CaptureMode mode, uint8_t skipFrames);
    StackFrame buildStackFrame(CrashContext& ctx, const WalkFrame& frame);
    std::vector<WalkFrame> captureRawStack(CrashContext& ctx, const CONTEXT& context, CaptureMode mode);
    CustomUnwindEntry lookupCustomFunction(uintptr_t address);
};

}
