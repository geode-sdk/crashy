#pragma once
#include <crashy/Extensions.hpp>
#include <crashy/util/Platform.hpp>

namespace crashy {

/// Simple symbolizer that uses dladdr to resolve a symbol from an address
/// This only works for functions that have an exported symbol in the binary
class CRASHY_DLL DlAddrSymbolizer : public Symbolizer {
public:
    bool symbolize(CrashContext& ctx, StackFrame& frame) override;
    int priority() const noexcept override;
};

}
