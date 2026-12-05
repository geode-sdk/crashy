#pragma once
#include "Types.hpp"

namespace crashy {

class ReportBuilder;
class CrashReport;

namespace Priority {
    constexpr int Highest = -1000;
    constexpr int Override = -100;
    constexpr int Default = 0;
    constexpr int Builtin = 100;
    constexpr int Lowest = 1000;
}

class Symbolizer {
public:
    virtual ~Symbolizer() = default;

    /// Called once for every stack frame. If you return true, other symbolizers in the chain won't be called.
    virtual bool symbolize(CrashContext& ctx, StackFrame& frame) noexcept = 0;

    /// Overrides the priority of this symbolizer, negative numbers called before positive numbers.
    virtual int priority() const noexcept {
        return 0;
    }
};

/// Fills the exception kind and description.
/// There's already a default classifier available, so this should only be used for custom exception codes.
class ExceptionClassifier {
public:
    virtual ~ExceptionClassifier() = default;

    /// Classifies the exception kind. If you return true, other classifiers in the chain won't be called.
    /// The intended purpose is for you to modify `exceptionDescription` with a custom string, e.g.
    /// if you have a custom exception code used with RaiseException and it was raised.
    ///
    /// Additionally, you can modify other fields in `ExceptionInfo`, but it's not recommended to change them.
    /// `info` is a shortcut and points to `ctx.exception`.
    virtual bool classify(CrashContext& ctx, ExceptionInfo& info) noexcept = 0;

    /// Overrides the priority of this classifier, negative numbers called before positive numbers.
    virtual int priority() const noexcept {
        return 0;
    }
};

/// Fills extra image information, such as user data pointer, during image classification.
class ImageClassifier {
public:
    virtual ~ImageClassifier() = default;

    virtual void classify(CrashContext& ctx, Image& image) noexcept = 0;

    /// Overrides the priority of this classifier, negative numbers called before positive numbers.
    virtual int priority() const noexcept {
        return 0;
    }
};

// TODO culprit resolver?

/// Adds extra information to the crash report
class InfoProvider {
public:
    virtual ~InfoProvider() = default;

    virtual void provide(CrashContext& ctx, ReportBuilder& report) noexcept = 0;

    virtual int priority() const noexcept {
        return 0;
    }
};

/// Processes the final crash report. This is called after the crash has been fully processed.
class Sink {
public:
    virtual ~Sink() = default;

    /// Receives the prepared report, which can be converted to string or manually processed.
    virtual void process(CrashReport& report) noexcept = 0;

    virtual int priority() const noexcept {
        return 0;
    }
};


// Platform specific extensions


/// Windows unwind hook
#ifdef CRASHY_IS_WINDOWS
class WindowsUnwindHook {
public:
    virtual ~WindowsUnwindHook() = default;

    /// Called when a stack frame is being unwound. If this frame belongs to you, return a pointer to `RUNTIME_FUNCTION`
    /// entry that describes this function. If you return nullptr, next unwind hook will be consulted.
    virtual void* entry(uint64_t address) = 0;

    /// Called to determine the base address of an image, if you return non-null from `entry`.
    virtual uint64_t imageBase(uint64_t address) = 0;
};
#endif

}
