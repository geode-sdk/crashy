#include <crashy/builtin/FunctionStartHelper.hpp>
#include <crashy/util/Function.hpp>

namespace crashy {

struct FunctionStartHelper::Impl {};

FunctionStartHelper::FunctionStartHelper() = default;

FunctionStartHelper::~FunctionStartHelper() = default;

bool FunctionStartHelper::symbolize(CrashContext& ctx, StackFrame& frame) {
    if (auto start = findFunctionStart(frame.address, frame.image)) {
        FoundFunctionStart found{};
        found.start = *start;
        found.offset = frame.address.sub(*start);
        return this->symbolizeWithin(ctx, frame, found);
    }
    return false;
}

}
