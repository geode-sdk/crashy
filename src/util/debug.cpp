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

}