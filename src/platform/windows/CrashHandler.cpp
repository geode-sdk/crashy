#include <crashy/CrashHandler.hpp>
#include <core/CrashHandlerImpl.hpp>
#include "WindowsBackend.hpp"

namespace crashy {

static WindowsBackend* backend(CrashHandler::Impl* impl) {
    return static_cast<WindowsBackend*>(impl->m_backend.get());
}

void CrashHandler::addSymbolSearchPath(asp::fs::Path path) {
    auto dbghelp = backend(m_impl.get())->dbgHelp();
    dbghelp->addSymbolPath(std::move(path));
}

void CrashHandler::addUnwindHook(WindowsUnwindHook* hook) {
    backend(m_impl.get())->addUnwindHook(hook);
}

}
