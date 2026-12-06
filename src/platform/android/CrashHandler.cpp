#include <crashy/CrashHandler.hpp>
#include <core/CrashHandlerImpl.hpp>
#include "AndroidBackend.hpp"

namespace crashy {

static AndroidBackend* backend(CrashHandler::Impl* impl) {
    return static_cast<AndroidBackend*>(impl->m_backend.get());
}

void CrashHandler::addUnwindHook(AndroidUnwindHook* hook) {
    backend(m_impl.get())->addUnwindHook(hook);
}

}
