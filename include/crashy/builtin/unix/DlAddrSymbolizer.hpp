#pragma once
#include <crashy/Extensions.hpp>

namespace crashy {

/// Simple symbolizer that uses dladdr to resolve a symbol from an address
/// This only works for functions that have an exported symbol in the binary
class DlAddrSymbolizer : public Symbolizer {
public:
    bool symbolize(CrashContext& ctx, StackFrame& frame) noexcept override;
    int priority() const noexcept override;
};

}
