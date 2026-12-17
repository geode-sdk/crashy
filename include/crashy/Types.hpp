#pragma once
#include <crashy/util/Platform.hpp>
#include <string>
#include <cstdint>
#include <cstddef>
#include <string_view>
#include <vector>
#include <asp/fs/Path.hpp>
#include "util/Address.hpp"
#include "util/OnceInit.hpp"
#include "Registers.hpp"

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

CRASHY_DLL std::string_view format_as(ExceptionKind kind);

/// Represents a loaded binary image (.exe, .dll, .so, .dylib)
struct CRASHY_DLL Image {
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

    /// Converts an Address to a relative offset from the base. If not contained, returns 0.
    RVA relative(Address address) const;

    /// Returns an AddressRange representing this image
    AddressRange range() const {
        return AddressRange { base, size };
    }
};

/// Represents a single function in the call stack
struct CRASHY_DLL StackFrame {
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

    /// Opaque flags for this stack frame. Should only be modified/checked with the helper methods.
    uint32_t flags = 0;

    /// Returns the offset of the instruction pointer from the base of the image.
    /// If the image is unknown, returns 0.
    RVA imageOffset() const;

    /// Formats the stack frame into a neat string format like `module.dll + 0x1234 (symbol + 0x56) | file.cpp:123 [description]`.
    std::string toString() const;


    /// Sets an 'inline' flag for this stack frame, indicating that it is a synthetic stack frame and wasn't an actual part of the stack.
    void setInline(bool isInline);
    /// Gets the 'inline' flag for this stack frame
    bool isInline() const;
    /// Sets whether this frame should be hidden in the stack trace. This is useful for some internal frames that shouldn't be shown to the user.
    void setHidden(bool isHidden);
    /// Gets whether this frame should be hidden in the stack trace.
    bool isHidden() const;
};

struct CRASHY_DLL Register {
    RegisterName name;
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

struct CRASHY_DLL CrashContext {
    ExceptionInfo exception;
    /// Filled by classifiers
    std::string exceptionDescription;
    uint64_t threadId;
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

    /// Retrieves the value of a register by name. This is a convenience function for lookup in `registers`.
    uintptr_t getRegister(RegisterName name) const;

    const Image* imageFor(Address address) const;
    const Image* imageByName(std::string_view name) const;

    /// This can be called to mark the crash report as 'degraded', and add an error message to the list of encountered errors.
    /// You can use this in a custom provider if you run into a severe error, which may lead to the crash report being incomplete or invalid.
    /// The error will be displayed in the generated crash report.
    void addProcessingError(std::string error);

    /// Returns the address in a `module.dll + 0x1234` form if it's inside a valid image, and an absolute address form otherwise.
    /// If `alwaysShowAbsolute` is true then absolute address is always returned, e.g. `0x12345678 (module.dll + 0x5678)`.
    std::string prettyAddress(Address address, bool alwaysShowAbsolute = false) const;

    /// This must not be called by user code, it is called once by the crash handler.
    /// Sets the list of images, automatically sorting it.
    void CRASHY_INTERNAL(setImages)(std::vector<Image> imgs);

    /// Pushes a new stack frame with `address` and `image` fields set.
    /// Not meant for user code, only for internal crash handling code.
    void CRASHY_INTERNAL(pushFrame)(Address address);
};

struct UserException {
    /// Custom error message that will be presented in the report
    std::string message;
    /// Arbitrary user pointer that will be copied into ExceptionInfo upon the crash
    void* userData = nullptr;
    /// Arbitrary exception code that will be copied into nativeCode of the ExceptionInfo
    uint32_t code = 0;
};

}
