#include "debug.hpp"

namespace crashy {

void breakpoint() {
    __builtin_debugtrap();
}

void breakpointOrDie() {
    if (isDebuggerAttached()) {
        breakpoint();
    }

    die();
}

void assertionFailure(std::string_view msg) {
    fmt::println(stderr, "Assertion failed: {}", msg);
    breakpointOrDie();
}

void warnLogImpl(std::string_view msg) {
    fmt::println(stderr, "{}", msg);
}

void _istr_xrange(size_t n, size_t cap) {
    fmt::println(stderr, "Index {} is out of bounds for InlineString with capacity {}", n, cap);
    breakpointOrDie();
}

}
