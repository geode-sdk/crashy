#pragma once
#include <crashy/Extensions.hpp>
#include <crashy/util/Platform.hpp>
#include <asp/ptr/BoxedString.hpp>

namespace crashy {

struct FoundFunctionStart {
    /// The absolute address of the function start, guaranteed to be within the frame's image
    Address start;
    /// Offset from the function start to the frame's address, just a shorthand for `frame.address - start`
    size_t offset;
    /// The demangled symbol, if any. Empty if a symbol wasn't found.
    asp::BoxedString symbol;
};

/// A symbolizer that takes a stack frame and tries to find the address where its function starts.
/// If one is found successfully, calls `symbolizeWithin`  which you are expected to override.
class CRASHY_DLL FunctionStartHelper : public Symbolizer {
public:
    FunctionStartHelper();
    ~FunctionStartHelper();

    bool symbolize(CrashContext& ctx, StackFrame& frame) override;
    virtual bool symbolizeWithin(CrashContext& ctx, StackFrame& frame, FoundFunctionStart& start) = 0;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}
