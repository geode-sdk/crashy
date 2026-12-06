#include <crashy/crashy.hpp>
#ifdef __linux__
# include <fenv.h>
#else
# include <float.h>
#endif

[[gnu::noinline]] void function() {
    volatile float zero = 0.f;
    fmt::println("{}", 1.f / zero);
}

int main() {
    /// Override float behavior to raise instead of ignoring division by zero
#ifdef __linux__
    feenableexcept(FE_DIVBYZERO | FE_INVALID);
#else
    unsigned int cw = 0;
    _controlfp_s(&cw, 0, _EM_ZERODIVIDE);
#endif

    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    function();

    return 1;
}
