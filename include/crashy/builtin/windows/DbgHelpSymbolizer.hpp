#pragma once
#include <crashy/Extensions.hpp>
#include <crashy/util/Platform.hpp>

namespace crashy {

class DbgHelpSession;

/// Symbolizer that uses DbgHelp to find symbols for a given address, using PDB files.
/// This is mostly internal and requires a shared dbghelp session to create.
class CRASHY_DLL DbgHelpSymbolizer : public Symbolizer {
public:
    DbgHelpSymbolizer(std::shared_ptr<DbgHelpSession> dbgHelp);
    ~DbgHelpSymbolizer();

    bool symbolize(CrashContext& ctx, StackFrame& frame) override;
    int priority() const noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}
