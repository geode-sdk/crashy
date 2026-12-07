#include <crashy/crashy.hpp>
#include <crashy/util/Platform.hpp>

[[gnu::noinline]] void illegal() {
#ifdef CRASHY_ARCH_X64
    __asm__ volatile("ud2");
#elif defined CRASHY_ARCH_ARM64
    __asm__ volatile(".inst 0xd4200000");
#else
    __builtin_trap();
#endif

    std::unreachable();
}

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    illegal();

    return 1;
}
