#include <crashy/crashy.hpp>
#include "util.hpp"

[[gnu::noinline]] void function() {
    function();

    // prevent tail calls, noinline doesn't prevent the compiler from doing them
    sideEffect();
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function();

    return 1;
}
