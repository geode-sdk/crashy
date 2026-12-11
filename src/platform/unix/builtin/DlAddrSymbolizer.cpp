#include <crashy/builtin/unix/DlAddrSymbolizer.hpp>
#include <crashy/util/Demangle.hpp>
#include <dlfcn.h>

namespace crashy {

bool DlAddrSymbolizer::symbolize(CrashContext& ctx, StackFrame& frame) {
    if (!frame.symbol.empty()) {
        // already set
        return false;
    }

    Dl_info info{};
    if (!dladdr(frame.address, &info)) {
        return false;
    }

    if (!info.dli_sname) {
        return false;
    }

    auto offset = frame.address.sub(info.dli_saddr);


    Demangler demangler{DemanglerOptions {
        .isClass = false,
    }};

    frame.symbol = demangler.demangleBoxed(info.dli_sname);
    frame.offset = offset;

    return true;
}

int DlAddrSymbolizer::priority() const noexcept {
    return 500; // Below Builtin
}

}
