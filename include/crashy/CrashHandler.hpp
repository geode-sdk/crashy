#pragma once
#include "Error.hpp"
#include "Types.hpp"
#include "Extensions.hpp"
#include <span>
#include <memory>
#include <asp/fs/Path.hpp>

namespace crashy {

enum class HandlerPreset {
    /// Only the core pipeline, no symbolizers, sinks or other providers
    Bare,

    /// Default preset with built-in providers
    Default,
};

class CRASHY_DLL CrashHandler {
public:
    class Impl;
    ~CrashHandler() = delete;

    /// Creates the process-wide handler if it does not yet exist,
    /// Does not install OS handlers (`install()` does it for you)
    static CrashHandler* create(HandlerPreset preset = HandlerPreset::Default);

    /// Returns the process-wide handler, or nullptr if it does not exist
    static CrashHandler* get();

    // Lifecycle

    /// Installs the global OS handler
    Result<> install();

    /// Enables the alternate stack for **this specific thread**, to make stack overflows catchable,
    /// and handle-able instead of resulting in a quiet segmentation fault.
    ///
    /// Note, and this is very important: **this must be called in every thread that may run into a stack overflow.**
    /// This function will allocate extra memory for an alternate stack, so in case this thread runs into a stack overflow,
    /// it should be handled gracefully by crashy. If this isn't called (or if it errors), usually a stack overflow halts the program without any handling.
    ///
    /// This function is idempotent, and calling it again in the same thread is no-op.
    Result<> enableStackOverflowGuard();

    /// Intentionally triggers a crash on this thread with the defined message and custom data.
    [[noreturn]] void triggerCrash(UserException info);

    // Configuration

    /// Sets what kinds of exceptions the handler should catch. By default, all kinds are caught.
    /// Some exceptions are uncatchable, and the handler may not run for them (such as stack overflows in some cases).
    /// Some exceptions are unskippable, so even if disabled, crashy will terminate the program (e.g. Abort)
    void setCaughtExceptions(std::span<const ExceptionKind> kinds);

    void addSymbolizer(Symbolizer* symbolizer);
    void addExceptionClassifier(ExceptionClassifier* classifier);
    void addPreCaptureHook(PreCaptureHook* hook);
    void addImageClassifier(ImageClassifier* classifier);
    void addInfoProvider(InfoProvider* provider);
    void addSink(Sink* sink);


    // Platform specific functions
#ifdef CRASHY_IS_WINDOWS
    void addSymbolSearchPath(asp::fs::Path path);
    void addUnwindHook(WindowsUnwindHook* hook);
#endif
#ifdef CRASHY_IS_ANDROID
    void addUnwindHook(AndroidUnwindHook* hook);
#endif

private:
    std::unique_ptr<Impl> m_impl;

    CrashHandler(std::unique_ptr<Impl> impl);
};

/// Intentionally triggers a crash on this thread with the defined message and custom data.
/// This uses the global handler. If no global handler is set, aborts instead.
[[noreturn]] CRASHY_DLL void triggerCrash(UserException info);

/// Shorthand for triggerCrash with no custom data and the given exception string.
/// Uses the global handler to intentionally trigger a crash, aborts if no handler is set.
[[noreturn]] inline void terminate(std::string reason) {
    triggerCrash({.message = std::move(reason)});
}

}
