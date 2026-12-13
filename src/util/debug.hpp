#pragma once
#include <crashy/util/Assert.hpp>
#include <Geode/Result.hpp>

namespace crashy {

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
void debugCheck(const geode::Result<T, E>& result) {
    if (result) {
        return;
    }

    if (isDebuggerAttached()) {
        breakpoint();
    }
}


}
