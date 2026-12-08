#include <crashy/builtin/FunctionStartHelper.hpp>
#include <crashy/builtin/windows/WindowsSymbolizerHelper.hpp>

namespace crashy {

// On windows, this class simply delegates to WindowsSymbolizerHelper, nothing fancy

struct FunctionStartHelper::Impl : WindowsSymbolizerHelper {
    FunctionStartHelper* self;

    bool symbolizeWithin(CrashContext& ctx, StackFrame& frame, FoundFunctionStart& start) override {
        return self->symbolizeWithin(ctx, frame, start);
    }
};

FunctionStartHelper::FunctionStartHelper() : m_impl(std::make_unique<Impl>()) {}

FunctionStartHelper::~FunctionStartHelper() = default;

bool FunctionStartHelper::symbolize(CrashContext& ctx, StackFrame& frame) {
    m_impl->self = this;
    return m_impl->symbolize(ctx, frame);
}

}
