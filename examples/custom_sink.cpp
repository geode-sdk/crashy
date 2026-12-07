#include <crashy/crashy.hpp>

struct MySink : crashy::Sink {
    void process(crashy::CrashReport& report) noexcept {
        // You can access the crash context directly to look at exception data
        auto& ctx = report.context();
        fmt::println("Caught a crash with exception code: {}", ctx.exception.nativeCode);

        // Or use `toString()` to get a string representation in the default format
        fmt::println("Crash report:\n{}", report.toString());

        fflush(stdout);
    }
};

[[gnu::noinline]] void function() {
    auto ptr = (volatile int*)0x1234567890;
    *ptr = 42;
}

int main() {
    auto h = crashy::CrashHandler::create();
    // Adding a custom sink will suppress the default one, so only your sink will be called
    h->addSink(new MySink());
    h->install().unwrap();

    function();

    return 1;
}
