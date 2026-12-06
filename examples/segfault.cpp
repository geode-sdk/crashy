#include <crashy/crashy.hpp>

[[gnu::noinline]] void function() {
    auto ptr = (volatile int*)0x1234567890;
    *ptr = 42;
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function();

    return 1;
}
