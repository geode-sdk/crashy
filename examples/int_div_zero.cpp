#include <crashy/crashy.hpp>

[[gnu::noinline]] void function() {
    volatile int zero = 0;
    fmt::println("{}", 47 / zero);
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function();

    return 1;
}
