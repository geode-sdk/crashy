#pragma once
#include <crashy/util/Platform.hpp>
#include <fmt/format.h>

namespace crashy {

[[noreturn]] CRASHY_DLL void assertionFailure(std::string_view msg);
CRASHY_DLL void warnLogImpl(std::string_view msg);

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

}
