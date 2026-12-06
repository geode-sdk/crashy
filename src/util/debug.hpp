#pragma once
#include <Geode/Result.hpp>
#include <fmt/format.h>

namespace crashy {

[[noreturn]] void assertionFailure(std::string_view msg);
void warnLogImpl(std::string_view msg);

template <typename... Args>
void warnLog(fmt::format_string<Args...> fmt, Args&&... args) {
    warnLogImpl(fmt::format(fmt, std::forward<Args>(args)...));
}

#define CRASHY_ASSERT(cond) \
    do { \
        if (!(cond)) { \
            crashy::assertionFailure("Assertion failed: " #cond); \
        } \
    } while (0)

#ifdef CRASHY_DEBUG
# define CRASHY_DEBUG_ASSERT(cond) CRASHY_ASSERT(cond)
# define CRASHY_DEBUG_LOG(...) ::crashy::warnLog(__VA_ARGS__)
#else
# define CRASHY_DEBUG_ASSERT(cond) do {} while (0)
# define CRASHY_DEBUG_LOG(...) do {} while (0)
#endif

[[noreturn]] void die();
bool isDebuggerAttached();
void breakpoint();

[[noreturn]] void breakpointOrDie();
[[noreturn]] void hang();

inline void breakpointIfDebug() {
    if (isDebuggerAttached()) {
        breakpoint();
    }
}

/// When debugging, this will print an error and trigger a breakpoint on failure.
/// In release, this will die on failure.
template <typename T, typename E>
T debugUnwrap(geode::Result<T, E> result) {
    if (result) {
        return std::move(result).unwrap();
    }

    if (isDebuggerAttached()) {
        breakpoint();
    }

    die();
}

/// When debugging, this will print an error and trigger a breakpoint on failure.
/// In release, this will ignore the result.
template <typename T, typename E>
void debugCheck(geode::Result<T, E> result) {
    if (result) {
        return;
    }

    if (isDebuggerAttached()) {
        breakpoint();
    }
}


}
