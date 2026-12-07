#pragma once
#include <crashy/Error.hpp>
#include <crashy/Types.hpp>
#include <crashy/Report.hpp>
#include <crashy/CrashHandler.hpp>
#include <util/debug.hpp>
#include "RawCrash.hpp"

namespace crashy {

enum class CaptureMode {
    Minimal,
    Full,
};

class PlatformBackend {
public:
    virtual ~PlatformBackend() = default;

    virtual void setup() = 0;
    virtual void installDefaultProviders(CrashHandler& handler) {}
    virtual Result<> install() = 0;
    virtual Result<void*> enableStackOverflowGuard() {
        return Err(ErrorKind::Unsupported);
    }
    virtual void freeStackOverflowStack(void* stack) {
        // must be overriden if enable is
        crashy::breakpointOrDie();
    }

    /// Converts the raw crash data into a structured crash context
    virtual void capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) = 0;

    // Called if no sinks are registered
    virtual void fallbackSink(const CrashReport& report) {}

    // Called when the crash handler is complete. Must not return
    [[noreturn]] virtual void terminate(CrashContext& ctx) {
        crashy::breakpointOrDie();
    }

    // Called when the user triggers a manual crash
    [[noreturn]] virtual void triggerCrash(UserException info) {
        std::abort();
    }
};

std::unique_ptr<PlatformBackend> createPlatformBackend();

}
