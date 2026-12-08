#pragma once
#include <crashy/Extensions.hpp>
#include <crashy/util/Platform.hpp>

namespace crashy {

/// Symbolizer that parses the export table of a PE image to try and find the name of a symbol.
/// It relies on pdata function tables to find function starts, and works worse without them.
/// If disassembler support is enabled, it also attempts to disasemble functions to find their ends heuristically.
class CRASHY_DLL PEExportSymbolizer : public Symbolizer {
public:
    PEExportSymbolizer();
    ~PEExportSymbolizer();

    bool symbolize(CrashContext& ctx, StackFrame& frame) override;
    int priority() const noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}
