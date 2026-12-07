#include <crashy/builtin/unix/UnixSignalClassifier.hpp>
#include <crashy/util/Demangle.hpp>
#include <crashy/util/Platform.hpp>
#include <crashy/util/Memory.hpp>
#include <platform/unix/UnixBackend.hpp>
#include <util/debug.hpp>

namespace crashy {

static std::string describeBytes(std::span<const uint8_t> bytes, size_t indexOfInstruction) {
    std::string out;
#if defined(CRASHY_ARCH_ARM64) || defined(CRASHY_ARCH_ARM)
    // Instructions are fixed size, we can highlight entire instruction that was decoded
    size_t instEnd = std::min(bytes.size(), indexOfInstruction + 4);
    for (size_t i = 0; i < bytes.size(); i++) {
        if (i == indexOfInstruction) {
            out += '[';
        }
        out += fmt::format("{:02x}", bytes[i]);
        if (i == instEnd - 1) {
            out += ']';
        }
        if (i != bytes.size() - 1) {
            out += ' ';
        }
    }
#else
    // Instructions are variable size, so we just highlight position of RIP with a pipe before the byte
    for (size_t i = 0; i < bytes.size(); i++) {
        if (i == indexOfInstruction) {
            out += "| ";
        }
        out += fmt::format("{:02x}", bytes[i]);
        if (i != bytes.size() - 1) {
            out += ' ';
        }
    }
#endif
    return out;
}

static std::string tryDecodeIllegalInstruction(Address address) {
    uint8_t buf[64];

    // read a couple instructions before & after the target
    size_t bytesBefore = 12;
    size_t bytesAfter = 16;

    while (bytesBefore > 0 && bytesAfter > 0) {
        Address readStart = address - bytesBefore;
        size_t readSize = bytesBefore + bytesAfter;

        if (!safeRead(readStart, buf, readSize)) {
            // failed to read, decrease window and try again
            bytesBefore -= 2;
            bytesAfter -= 2;
            continue;
        }

        return describeBytes({ buf, readSize }, bytesBefore);
    }

    return "";
}

bool UnixSignalClassifier::classify(CrashContext& ctx, ExceptionInfo& info) {
    auto data = static_cast<UnixExceptionData*>(ctx.exception.nativeData);
    CRASHY_ASSERT(data);

    if (info.kind == ExceptionKind::StackOverflow) {
        ctx.exceptionDescription = "The thread has exhausted its stack space";
        return true;
    }

    switch (info.nativeCode) {
        case SIGSEGV: {
            std::string subreason;
            switch (info.nativeSubcode) {
                case SEGV_MAPERR: subreason = "address not mapped to object"; break;
                case SEGV_ACCERR: subreason = "invalid permissions for mapped object"; break;
                default: subreason = fmt::format("unknown subcode {}", info.nativeSubcode); break;
            }
            ctx.exceptionDescription = fmt::format("Could not access memory at {} ({})", info.faultAddress, subreason);
        } break;

        case SIGBUS: {
            std::string subreason;
            switch (info.nativeSubcode) {
                case BUS_ADRALN: subreason = "invalid address alignment"; break;
                case BUS_ADRERR: subreason = "non-existent physical address"; break;
                case BUS_OBJERR: subreason = "object specific hardware error"; break;
                default: subreason = fmt::format("unknown subcode {}", info.nativeSubcode); break;
            }
            ctx.exceptionDescription = fmt::format("Bus error at {} ({})", info.faultAddress, subreason);
        } break;

        case SIGILL: {
            std::string subreason;
            switch (info.nativeSubcode) {
                case ILL_ILLOPC: subreason = "illegal opcode"; break;
                case ILL_ILLOPN: subreason = "illegal operand"; break;
                case ILL_ILLADR: subreason = "illegal addressing mode"; break;
                case ILL_ILLTRP: subreason = "illegal trap"; break;
                case ILL_PRVOPC: subreason = "privileged opcode"; break;
                case ILL_PRVREG: subreason = "privileged register"; break;
                case ILL_COPROC: subreason = "coprocessor error"; break;
                case ILL_BADSTK: subreason = "internal stack error"; break;
                default: subreason = fmt::format("unknown subcode {}", info.nativeSubcode); break;
            }

            ctx.exceptionDescription = fmt::format("Illegal instruction at {} ({})", info.instructionAddress, subreason);
            auto desc = tryDecodeIllegalInstruction(info.instructionAddress);
            if (!desc.empty()) {
                ctx.exceptionDescription += fmt::format(". Instruction bytes:\n{}", desc);
            }
        } break;

        case SIGFPE: {
            std::string subreason;
            switch (info.nativeSubcode) {
                case FPE_INTDIV: subreason = "integer divide by zero"; break;
                case FPE_INTOVF: subreason = "integer overflow"; break;
                case FPE_FLTDIV: subreason = "floating point divide by zero"; break;
                case FPE_FLTOVF: subreason = "floating point overflow"; break;
                case FPE_FLTUND: subreason = "floating point underflow"; break;
                case FPE_FLTRES: subreason = "floating point inexact result"; break;
                case FPE_FLTINV: subreason = "floating point invalid operation"; break;
                case FPE_FLTSUB: subreason = "subscript out of range"; break;
                default: subreason = fmt::format("unknown subcode {}", info.nativeSubcode); break;
            }
            ctx.exceptionDescription = fmt::format("Floating point exception at {} ({})", info.instructionAddress, subreason);
        } break;

        case SIGTRAP: {
            ctx.exceptionDescription = fmt::format("Breakpoint hit at {}", info.instructionAddress);
        } break;

        case SIGABRT: {
            ctx.exceptionDescription = "Program was aborted, such as by calling abort() or due to a failed assertion";
        } break;

        default: return false;
    }

    return true;
}

int UnixSignalClassifier::priority() const noexcept {
    return Priority::Builtin;
}

}