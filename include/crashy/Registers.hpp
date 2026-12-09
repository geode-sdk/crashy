#pragma once
#include <crashy/util/Platform.hpp>
#include <string_view>
#include <cstdint>

namespace crashy {

#ifdef CRASHY_ARCH_X64
enum class RegisterName : uint8_t {
    Rax, Rbx, Rcx, Rdx,
    Rsi, Rdi, Rsp, Rbp,
    R8, R9, R10, R11,
    R12, R13, R14, R15,
    Rip, Rflags,
};
#elif defined (CRASHY_ARCH_ARM64)
enum class RegisterName : uint8_t {
    X0, X1, X2, X3,
    X4, X5, X6, X7,
    X8, X9, X10, X11,
    X12, X13, X14, X15,
    X16, X17, X18, X19,
    X20, X21, X22, X23,
    X24, X25, X26, X27,
    X28,
    Fp, Lr, Sp, Pc, Cpsr,
};
#elif defined (CRASHY_ARCH_ARM)
enum class RegisterName : uint8_t {
    R0, R1, R2, R3,
    R4, R5, R6, R7,
    R8, R9, R10, R11,
    R12,
    Sp, Lr, Pc, Cpsr,
};
#endif

// Common aliases
namespace CommonRegister {
#ifdef CRASHY_ARCH_X64
    inline constexpr auto SP = RegisterName::Rsp;
    inline constexpr auto PC = RegisterName::Rip;
#elif defined(CRASHY_ARCH_ARM64)
    inline constexpr auto SP = RegisterName::Sp;
    inline constexpr auto PC = RegisterName::Pc;
#elif defined(CRASHY_ARCH_ARM)
    inline constexpr auto SP = RegisterName::Sp;
    inline constexpr auto PC = RegisterName::Pc;
#endif
}

CRASHY_DLL std::string_view format_as(RegisterName reg);

}
