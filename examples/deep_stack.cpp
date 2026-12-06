#include <crashy/crashy.hpp>
#include "util.hpp"

[[gnu::noinline]] void function(size_t rem) {
    if (rem == 0) {
        std::abort();
    } else {
        function(rem - 1);
    }

    // prevent tail calls, noinline doesn't prevent the compiler from doing them
    sideEffect();
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function(1024);

    return 1;
}
