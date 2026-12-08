#pragma once
#include "Types.hpp"
#include <optional>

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
    virtual bool symbolize(CrashContext& ctx, StackFrame& frame) = 0;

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
    virtual bool classify(CrashContext& ctx, ExceptionInfo& info) = 0;

    /// Overrides the priority of this classifier, negative numbers called before positive numbers.
    virtual int priority() const noexcept {
        return 0;
    }
};

/// Calls user code right when a crash occurs, before processing it fully.
/// The passed context only has the `crashTime` and `exception` fields initialized, with everything else empty.
/// This hook will be called before other work takes place, such as stack unwinding, image collection or register collection.
class PreCaptureHook {
public:
    virtual ~PreCaptureHook() = default;

    virtual void process(CrashContext& context) = 0;

    /// Overrides the priority of this hook, negative numbers called before positive numbers.
    virtual int priority() const noexcept {
        return 0;
    }
};

/// Fills extra image information, such as user data pointer, during image classification.
class ImageClassifier {
public:
    virtual ~ImageClassifier() = default;

    /// Note: this must not modify the image's base address or size, that will break the crash report.
    virtual void classify(CrashContext& ctx, Image& image) = 0;

    /// Overrides the priority of this classifier, negative numbers called before positive numbers.
    virtual int priority() const noexcept {
        return 0;
    }
};

/// Adds extra information to the crash report
class InfoProvider {
public:
    virtual ~InfoProvider() = default;

    virtual void provide(CrashContext& ctx, ReportBuilder& report) = 0;

    virtual int priority() const noexcept {
        return 0;
    }
};

/// Processes the final crash report. This is called after the crash has been fully processed.
class Sink {
public:
    virtual ~Sink() = default;

    /// Receives the prepared report, which can be converted to string or manually processed.
    virtual void process(CrashReport& report) = 0;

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
    virtual void* entry(Address address) = 0;

    /// Called to determine the base address of an image, if you return non-null from `entry`.
    virtual Address imageBase(Address address) = 0;
};
#endif

/// Android unwind hook
#ifdef CRASHY_IS_ANDROID
struct CRASHY_DLL AndroidUnwinderContext {
    uintptr_t getPC();
    uintptr_t getSP();

    std::optional<uintptr_t> readPtr(Address address);

    void setReg(int reg, uintptr_t value);
    void setPC(uintptr_t value);
    void setSP(uintptr_t value);

private:
    friend class AndroidUnwinder;

    struct Private;
    Private* m_context;

    AndroidUnwinderContext(Private* context) : m_context(context) {}
};

class AndroidUnwindHook {
public:
    virtual ~AndroidUnwindHook() = default;

    /// Called when a stack frame is being unwound. If this frame belongs to you and cannot be unwound with the generic unwinder,
    /// you must unwind manually. The `AndroidUnwinderContext` struct can help you facilitate that. Return `true` if you performed manual unwinding.
    virtual bool unwind(AndroidUnwinderContext& ctx) = 0;
};
#endif

}
