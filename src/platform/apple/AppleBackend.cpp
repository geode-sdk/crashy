#include "AppleBackend.hpp"
#include <crashy/util/Platform.hpp>
#include <asp/fs.hpp>
#include <util/debug.hpp>
#include <dlfcn.h>
#include <link.h>

namespace crashy {

Address AppleBackend::getPC(ucontext_t* context) {
    // TODO
}

void AppleBackend::captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) {
    // TODO
}

void AppleBackend::captureRegisters(CrashContext& ctx, const ucontext_t& context) {
    auto& ss = context.uc_mcontext;
    auto reg = [&](std::string_view name, uintptr_t value) {
        ctx.registers.push_back({
            .name = name,
            .value = value,
        });
    };

    // TODO
}

void AppleBackend::captureImages(CrashContext& ctx) {
    // TODO
}

}
