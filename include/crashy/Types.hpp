#pragma once
#include <string>
#include <cstdint>
#include <cstddef>
#include <string_view>
#include <vector>
#include <asp/fs/Path.hpp>
#include "util/Address.hpp"
#include "util/OnceInit.hpp"

namespace crashy {

/// The kind of exception the crash handler may catch
enum class ExceptionKind : uint8_t {
    /// All other exceptions not listed below.
    Other,

    /// An error happened when accessing a memory address, such as missing permissions, page not mapped, wrong alignment, etc.
    /// Represents `EXCEPTION_ACCESS_VIOLATION` on Windows, and `SIGSEGV` or `SIGBUS` on POSIX.
    AccessViolation,
    /// A breakpoint was hit
    Breakpoint,
    /// An illegal instruction was executed, such as an invalid opcode or a privileged instruction.
    IllegalInstruction,
    /// A floating point operation failed, such as division by zero or overflow.
    FloatingPoint,
    /// An integer operation failed, such as division by zero or overflow.
    Integer,
    /// The stack of the thread overflowed, such as by infinite recursion.
    StackOverflow,
    /// An unhandled C++ exception was thrown
    CppException,
    /// The program was aborted due to a call to `abort()`, such as by an assertion failure.
    Abort,
    /// Internal code for user-defined exceptions
    User,
};

inline std::string_view format_as(ExceptionKind kind) {
    switch (kind) {
        case ExceptionKind::AccessViolation: return "Access Violation";
        case ExceptionKind::Breakpoint: return "Breakpoint";
        case ExceptionKind::IllegalInstruction: return "Illegal Instruction";
        case ExceptionKind::FloatingPoint: return "Floating Point Exception";
        case ExceptionKind::StackOverflow: return "Stack Overflow";
        case ExceptionKind::CppException: return "C++ Exception";
        case ExceptionKind::Abort: return "Abort";
        case ExceptionKind::Integer: return "Integer Exception";
        case ExceptionKind::Other: break;
        case ExceptionKind::User: return "User Exception";
    }

    return "Other Exception";
}

/// Represents a loaded binary image (.exe, .dll, .so, .dylib)
struct Image {
    Address base;
    size_t size = 0;
    /// The name of the image. This may be a full path, a filename or an arbitrary string.
    std::string name;
    /// Custom application data that can be set via ImageClassifier.
    void* userData = nullptr;

    /// Returns a short name for the image, which may be the filename or a constant string if the filename isn't known.
    std::string_view shortName() const;

    /// Checks if the image contains the given absolute memory address
    bool contains(Address address) const;

    /// Converts an Address to a relative offset from the base. If not contained, returns the absolute address.
    Address relative(Address address) const;
};

struct StackFrameDebug {
    /// The source file name
    std::string file;
    /// The line number in the source file, or 0 if unavailable
    uint32_t line = 0;
};

/// Represents a single function in the call stack
struct StackFrame {
    Address address;
    /// Borrowed pointer to the image, this must not outlive the crash context.
    /// This can be null when an image cannot be determined for this frame.
    const Image* image = nullptr;

    /// Name of the function, if available
    std::string symbol;
    /// Offset within the symbol or start of a function, or 0 if unavailable
    uintptr_t offset = 0;

    /// The source file name
    std::string file;
    /// The line number in the source file, or 0 if unavailable
    uint32_t line = 0;

    /// Custom description for the stack frame, e.g. "hook handler" or "JIT frame"
    /// Can be overridden with a custom Symbolizer.
    std::string description;

    /// Custom application data that can be set via Symbolizer.
    void* userData = nullptr;

    /// Returns the offset of the instruction pointer from the base of the image.
    /// If the image is unknown, returns the absolute address.
    ptrdiff_t imageOffset() const;

    /// Formats the stack frame into a neat string format
    std::string toString() const;
};

struct Register {
    std::string_view name;
    uintptr_t value = 0;
    std::string description;
    void* userData = nullptr;

    /// Formats the register state into a neat string format
    std::string toString() const;
};

struct ExceptionInfo {
    ExceptionKind kind = ExceptionKind::Other;
    /// Signal number on Unix, exception code on Windows
    uint32_t nativeCode = 0;
    /// 0 on Windows, si_code on Unix
    int32_t nativeSubcode = 0;
    /// May sometimes be set if there's additional information about the root cause of an exception.
    /// For example during aborts on Windows, this may say more detail such as "pure virtual function called",
    /// or which function received an invalid parameter.
    std::string exceptionCause;

    /// Address of the faulting instruction
    Address instructionAddress;
    /// Address of the faulting memory access, if applicable. Null for non-memory exceptions.
    Address faultAddress = nullptr;
    /// Pointer to platform-specific native data.
    /// This is internal to crashy, and should not be used.
    void* nativeData = nullptr;
    /// Arbitrary user pointer that can be set by an exception classifier or by code that purposefully triggers a crash.
    void* userData = nullptr;
};

enum class StackTruncation : uint8_t {
    /// The stack is complete, and ends at the expected entry point (e.g. thread start)
    None,
    /// The stack is truncated, due to there being too many stack frames.
    TooManyFrames,
    /// The stack is truncated due to an unwind failure. The entire stack trace may be corrupted and shouldn't be relied upon.
    UnwindFailure,
    /// The stack may be truncated or corrupted due to an unknown reason.
    Other,
};

struct CrashContext {
    ExceptionInfo exception;
    /// Filled by classifiers
    std::string exceptionDescription;
    std::string threadName;
    asp::SystemTime crashTime;

    /// List of images, sorted by the base address (ascending). This should only be set with the `setImages` helper.
    OnceInit<std::vector<Image>> images;
    std::vector<StackFrame> frames;
    /// If the stack is cut off and incomplete, this may be set to a value other than `None` to indicate the reason.
    /// Usually this happens with stack overflows, or otherwise if the amount of stack frames exceeds the limit.
    StackTruncation stackTruncation = StackTruncation::None;
    std::vector<Register> registers;

    /// Processing errors encountered during crash handling, see `addProcessingError`.
    std::vector<std::string> processingErrors;

    /// Custom data pointer that can be overriden by the user of the library
    void* userData = nullptr;

    const Image* imageFor(Address address) const;
    const Image* imageByName(std::string_view name) const;

    /// This must not be called by user code, it is called once by the crash handler.
    /// Sets the list of images, automatically sorting it.
    void setImages(std::vector<Image> imgs);

    /// This can be called to mark the crash report as 'degraded', and add an error message to the list of encountered errors.
    /// You can use this in a custom provider if you run into a severe error, which may lead to the crash report being incomplete or invalid.
    /// The error will be displayed in the generated crash report.
    void addProcessingError(std::string error);

    /// Returns the address in a `module.dll + 0x1234` form if it's inside a valid image, and an absolute address form otherwise.
    /// If `alwaysShowAbsolute` is true then absolute address is always returned, e.g. `0x12345678 (module.dll + 0x5678)`.
    std::string prettyAddress(Address address, bool alwaysShowAbsolute = false) const;
};

struct StackBounds {
    Address low;
    Address high;

    operator bool() const {
        return low && high;
    }
};

struct UserException {
    /// Custom error message that will be presented in the report
    std::string message;
    /// Arbitrary user pointer that will be copied into ExceptionInfo upon the crash
    void* userData = nullptr;
};

}
