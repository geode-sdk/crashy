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
    fmt::print(stderr, "Assertion failed: {}\n", msg);
    breakpointOrDie();
}

void _istr_xrange(size_t n, size_t cap) {
    fmt::print(stderr, "Index {} is out of bounds for InlineString with capacity {}\n", n, cap);
    breakpointOrDie();
}

}
