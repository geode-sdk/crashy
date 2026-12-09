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

// dllexport macro
#ifdef _WIN32
# ifdef CRASHY_EXPORTING
#  define CRASHY_DLL __declspec(dllexport)
# else
#  define CRASHY_DLL __declspec(dllimport)
# endif
#else
# ifdef CRASHY_EXPORTING
#  define CRASHY_DLL __attribute__((visibility("default")))
# else
#  define CRASHY_DLL
# endif
#endif

#ifdef CRASHY_ENABLE_INTERNALS
# define CRASHY_INTERNAL(x) (x)
#else
# define CRASHY_INTERNAL(x) _crashy_internal_ ## x
#endif
