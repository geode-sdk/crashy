#include <crashy/crashy.hpp>

// install a custom symbolizer that crashes
struct MySymbolizer : crashy::Symbolizer {
    bool symbolize(crashy::CrashContext& ctx, crashy::StackFrame& frame) noexcept {
        auto ptr = (volatile int*)0x1234;
        *ptr = 41;
        return false;
    }
};

[[gnu::noinline]] void function() {
    auto ptr = (volatile int*)0x1234567890;
    *ptr = 42;
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->addSymbolizer(new MySymbolizer());
    h->install().unwrap();

    function();

    return 1;
}
