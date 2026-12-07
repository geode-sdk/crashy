#include <crashy/crashy.hpp>

[[gnu::noinline]] void function() {
    crashy::triggerCrash(crashy::UserException {
        .message = "user triggered crash in user_exception.cpp!",
    });
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function();

    return 1;
}
