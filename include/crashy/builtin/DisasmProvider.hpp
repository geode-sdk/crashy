#pragma once

#ifdef CRASHY_DISASM
#include <crashy/util/Platform.hpp>
#include <crashy/Extensions.hpp>

namespace crashy {

struct DisasmOptions {
    /// How many instructions to disassemble before the crashing instruction
    size_t instructionsBefore = 8;
    /// How many instructions to disassemble after the crashing instruction
    /// Note that this includes the crashing instruction, so setting it to 1 will not disassemble any instructions after the crashing one.
    size_t instructionsAfter = 5;
};

/// Provides disassembly of key instructions after a crash
class CRASHY_DLL DisasmProvider : public InfoProvider {
public:
    DisasmProvider(DisasmOptions&& options = {});
    ~DisasmProvider();

    void provide(CrashContext& ctx, ReportBuilder& report) override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}

#endif
