#include <crashy/builtin/windows/WindowsSymbolizerHelper.hpp>
#include <crashy/module/PEModule.hpp>
#include <crashy/util/Function.hpp>

namespace crashy {

struct WindowsSymbolizerHelper::Impl {};

WindowsSymbolizerHelper::WindowsSymbolizerHelper() : m_impl(std::make_unique<Impl>()) {}

WindowsSymbolizerHelper::~WindowsSymbolizerHelper() = default;

bool WindowsSymbolizerHelper::symbolize(CrashContext& ctx, StackFrame& frame) {
    auto image = frame.image;
    if (!image) return false;

    auto module = getPEModule(image->base);
    if (!module) return false;

    std::optional<Address> start;
    std::optional<PEExport> exp;

    if ((start = crashy::findFunctionStart(frame.address))) {
        CRASHY_ASSERT(image->contains(*start));
        exp = module->getExportByRva(image->relative(*start));
    } else {
        // This function is not in the pdata or custom function tables, which means we don't have reliable function boundaries
        exp = module->getExportByRvaInside(image->relative(frame.address));
        if (exp) {
            start = image->base.add(exp->functionRva);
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
        found.symbol = exp->symbol;
    }

    return this->symbolizeWithin(ctx, frame, found);
}

}
