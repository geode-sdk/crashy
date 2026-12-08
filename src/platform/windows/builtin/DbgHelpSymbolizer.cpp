#include <crashy/builtin/windows/DbgHelpSymbolizer.hpp>
#include <platform/windows/DbgHelpSession.hpp>

namespace crashy {

struct DbgHelpSymbolizer::Impl {
    std::shared_ptr<DbgHelpSession> dbgHelp;
};

DbgHelpSymbolizer::DbgHelpSymbolizer(std::shared_ptr<DbgHelpSession> dbgHelp)
    : m_impl(std::make_unique<Impl>(std::move(dbgHelp))) {}

DbgHelpSymbolizer::~DbgHelpSymbolizer() {}

bool DbgHelpSymbolizer::symbolize(CrashContext& ctx, StackFrame& frame) {
    auto symbol = m_impl->dbgHelp->lookup(frame.address);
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
