#include "DbgHelpSymbolizer.hpp"

namespace crashy {

DbgHelpSymbolizer::DbgHelpSymbolizer(std::shared_ptr<DbgHelpSession> dbgHelp) : m_dbgHelp(std::move(dbgHelp)) {}

DbgHelpSymbolizer::~DbgHelpSymbolizer() {}

bool DbgHelpSymbolizer::symbolize(CrashContext& ctx, StackFrame& frame) noexcept {
    auto symbol = m_dbgHelp->lookup(frame.address);
    if (!symbol) {
        return false;
    }

    frame.symbol = std::move(symbol->name);
    frame.offset = symbol->offset;
    frame.file = std::move(symbol->file);
    frame.line = symbol->line;

    return true;
}

int DbgHelpSymbolizer::priority() const noexcept {
    return Priority::Builtin;
}

}
