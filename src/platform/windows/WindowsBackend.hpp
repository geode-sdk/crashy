#pragma once
#include <core/PlatformBackend.hpp>
#include "DbgHelpSession.hpp"
#include "WindowsSemaphore.hpp"

#include <Windows.h>

namespace crashy {

static constexpr uint32_t CPP_EXCEPTION_NUMBER = 0xe06d7363;

struct CustomUnwindEntry;

struct WalkFrame {
    Address pc;
    Address imageBase;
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
    Result<void*> enableStackOverflowGuard() override;
    void freeStackOverflowStack(void* stack) override;

    void capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) override;
    void fallbackSink(const CrashReport& report) override;

    std::shared_ptr<DbgHelpSession> dbgHelp() const;
    void addUnwindHook(WindowsUnwindHook* hook);

    void report(RawCrash& crash);

private:
    WindowsSemaphore m_semaphore;
    std::shared_ptr<DbgHelpSession> m_dbgHelp;
    std::vector<WindowsUnwindHook*> m_unwindHooks;
    std::optional<RawCrash> m_currentCrash;
    std::optional<RawCrash> m_oldCrash;

    void captureThreadName(CrashContext& ctx, const RawCrash& rawCrash);
    void captureException(CrashContext& ctx, const RawCrash& rawCrash);
    void captureRegisters(CrashContext& ctx, const CONTEXT& context);
    void captureImages(CrashContext& ctx);
    void captureStack(CrashContext& ctx, const StackBounds& stackBounds, const CONTEXT& context, CaptureMode mode, uint8_t skipFrames);
    StackFrame buildStackFrame(CrashContext& ctx, const WalkFrame& frame);
    std::vector<WalkFrame> captureRawStack(CrashContext& ctx, const StackBounds& stackBounds, const CONTEXT& context, CaptureMode mode);
    CustomUnwindEntry lookupCustomFunction(Address address);

    void handlerThread();
};

}
