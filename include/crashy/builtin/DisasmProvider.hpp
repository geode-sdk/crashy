#pragma once

#ifdef CRASHY_DISASM
#include <crashy/util/Platform.hpp>
#include <crashy/Extensions.hpp>

namespace crashy {

struct DisasmOptions {
    size_t instructionsBefore = 8;
    size_t instructionsAfter = 5;
};

/// Provides disassembly of key instructions after a crash
class CRASHY_DLL DisasmProvider : public InfoProvider {
public:
    DisasmProvider(DisasmOptions options = {});
    ~DisasmProvider();

    void provide(CrashContext& ctx, ReportBuilder& report) override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}

#endif
