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

class CrashHandler {
public:
    class Impl;

    /// Creates the process-wide handler if it does not yet exist,
    /// Does not install OS handlers (`install()` does it for you)
    static CrashHandler* create(HandlerPreset preset = HandlerPreset::Default);

    /// Returns the process-wide handler, or nullptr if it does not exist
    static CrashHandler* get();

    // Lifecycle

    Result<> install();

    // Configuration

    /// Sets what kinds of exceptions the handler should catch. By default, all kinds are caught.
    /// Some exceptions are uncatchable, and the handler may not run for them (such as stack overflow on some platforms).
    /// Some exceptions are unskippable, so even if disabled, crashy will terminate the program (e.g. Abort)
    void setCaughtExceptions(std::span<const ExceptionKind> kinds);

    void addSymbolizer(Symbolizer* symbolizer);
    void addExceptionClassifier(ExceptionClassifier* classifier);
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

}
