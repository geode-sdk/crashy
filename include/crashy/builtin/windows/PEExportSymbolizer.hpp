#pragma once
#include <crashy/Extensions.hpp>
#include <crashy/util/Platform.hpp>
#include "WindowsSymbolizerHelper.hpp"

namespace crashy {

/// Symbolizer that parses the export table of a PE image to try and find the name of a symbol.
/// It relies on pdata function tables to find function starts, and works worse without them.
/// If disassembler support is enabled, it also attempts to disasemble functions to find their ends heuristically.
class CRASHY_DLL PEExportSymbolizer : public WindowsSymbolizerHelper {
public:
    // Note: I would use 'using WindowsSymbolizerHelper::WindowsSymbolizerHelper;' here,
    // but it segfaults clang and I don't have time to figure this out right now
    PEExportSymbolizer();
    ~PEExportSymbolizer();

    bool symbolizeWithin(CrashContext& ctx, StackFrame& frame, FoundFunctionStart& start) override;
    int priority() const noexcept override;
};

}
