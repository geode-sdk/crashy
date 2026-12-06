#pragma once

// Compile time platform detection
// CMake already sets OS defines (CRASHY_IS_ANDROID, CRASHY_IS_UNIX, CRASHY_IS_IOS, etc.)
// We set the architecture-specific macros here


#if defined(__x86_64__) || defined(_M_X64)
# define CRASHY_ARCH_X64
#elif defined(__i386__) || defined(_M_IX86)
# define CRASHY_ARCH_X86
#elif defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
# define CRASHY_ARCH_ARM64
#elif defined(__arm__)
# define CRASHY_ARCH_ARM
#else
# error Unsupported architecture
#endif
