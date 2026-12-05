#include <crashy/crashy.hpp>

[[gnu::noinline]] void function() {
    // TODO: this does not work as intended
    std::abort();
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function();

    return 1;
}
