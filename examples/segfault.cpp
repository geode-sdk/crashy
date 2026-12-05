#include <crashy/crashy.hpp>

[[gnu::noinline]] void function() {
    volatile int* ptr = nullptr;
    *ptr = 42;
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function();

    return 1;
}
