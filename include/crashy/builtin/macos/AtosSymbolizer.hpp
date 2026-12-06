#pragma once
#include <crashy/Extensions.hpp>

namespace crashy {

class AtosSymbolizer : public Symbolizer {
public:
    AtosSymbolizer();
    ~AtosSymbolizer();

    bool symbolize(CrashContext& ctx, StackFrame& frame) noexcept override;
    int priority() const noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

    void initialize(CrashContext& ctx);
};

}
