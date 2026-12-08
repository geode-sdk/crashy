#include <crashy/builtin/windows/WindowsSymbolizerHelper.hpp>
#include "PEModule.hpp"

namespace crashy {

struct WindowsSymbolizerHelper::Impl {
    std::shared_ptr<ModuleSymbolCache> m_cache;
};

WindowsSymbolizerHelper::WindowsSymbolizerHelper()
    : m_impl(std::make_unique<Impl>(sharedSymbolCache())) {}

WindowsSymbolizerHelper::~WindowsSymbolizerHelper() = default;

bool WindowsSymbolizerHelper::symbolize(CrashContext& ctx, StackFrame& frame) {
    auto image = frame.image;
    if (!image) return false;

    auto& module = m_impl->m_cache->getModule(image->base);

    std::optional<Address> start;
    Export* exp = nullptr;

    if ((start = crashy::findFunctionStart(frame.address))) {
        CRASHY_ASSERT(image->contains(*start));
        exp = module.findFunctionByRva(image->relative(*start));
    } else {
        // This function is not in the pdata or custom function tables, which means we don't have reliable function boundaries
        exp = module.findFunctionByRvaInside(image->relative(frame.address));
        if (exp) {
            start = exp->function(image->base);
        }
    }

    if (!start) {
        // found nothing
        return false;
    }

    // collect what we have
    FoundFunctionStart found{};
    found.start = *start;
    found.offset = frame.address.sub(*start);
    if (exp) {
        found.symbol = exp->symbol(m_impl->m_cache->m_demangler, image->base);
    }

    return this->symbolizeWithin(ctx, frame, found);
}

}
