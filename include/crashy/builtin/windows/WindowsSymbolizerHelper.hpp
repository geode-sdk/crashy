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
    /// The demangled PE symbol, if any. Empty if a symbol wasn't found.
    asp::BoxedString symbol;
};

/// A helper for windows symbolizers that finds the function start for you and invokes the code of your (derived) symbolizer.
/// This is a separate class because such task is notably difficult to do correctly.
///
/// This helper will first try to use function tables and unwind hooks in order to find the correct function bounds for the frame.
/// If that fails (leaf functions, jit), it instead will try looking at PE exports and optionally disassembling code to trace boundaries.
/// If function boundaries are found with high confidence, it will call `symbolizeWithin`, which is a function you should override and do actual symbolization.
class CRASHY_DLL WindowsSymbolizerHelper : public Symbolizer {
public:
    WindowsSymbolizerHelper();
    ~WindowsSymbolizerHelper();

    bool symbolize(CrashContext& ctx, StackFrame& frame) override;
    virtual bool symbolizeWithin(CrashContext& ctx, StackFrame& frame, FoundFunctionStart& start) = 0;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}
