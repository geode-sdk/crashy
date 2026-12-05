#pragma once
#include <crashy/Extensions.hpp>
#include <platform/windows/DbgHelpSession.hpp>

namespace crashy {

class DbgHelpSymbolizer : public Symbolizer {
public:
    DbgHelpSymbolizer(std::shared_ptr<DbgHelpSession> dbgHelp);
    ~DbgHelpSymbolizer();

    bool symbolize(CrashContext& ctx, StackFrame& frame) noexcept override;
    int priority() const noexcept override;

private:
    std::shared_ptr<DbgHelpSession> m_dbgHelp;
};

}
