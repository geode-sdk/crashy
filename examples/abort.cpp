#include <crashy/crashy.hpp>

[[gnu::noinline]] void function() {
    std::abort();
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function();

    return 1;
}
