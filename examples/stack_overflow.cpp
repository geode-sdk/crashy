#include <crashy/crashy.hpp>
#include "util.hpp"

[[gnu::noinline]] void function() {
    // to prevent making the stack trace massive, inject some huge stack variables
    volatile char mem[16384];
    sideEffect(mem);

    function();

    // prevent tail calls, noinline doesn't prevent the compiler from doing them
    sideEffect();
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();
    auto guard = h->enableStackOverflowGuard().unwrap();

    function();

    return 1;
}
