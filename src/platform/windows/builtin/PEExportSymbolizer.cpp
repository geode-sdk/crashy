#include <crashy/builtin/windows/PEExportSymbolizer.hpp>

namespace crashy {

PEExportSymbolizer::PEExportSymbolizer() = default;

PEExportSymbolizer::~PEExportSymbolizer() = default;

bool PEExportSymbolizer::symbolizeWithin(CrashContext& ctx, StackFrame& frame, FoundFunctionStart& start) {
    if (start.symbol.empty()) return false;

    frame.symbol = start.symbol;
    frame.offset = start.offset;

    return true;
}

int PEExportSymbolizer::priority() const noexcept {
    // Less reliable than dbghelp
    return Priority::Lowest;
}

}
