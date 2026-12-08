#pragma once
#include <crashy/util/Platform.hpp>
#include <crashy/Extensions.hpp>

namespace crashy {

class CRASHY_DLL AtosSymbolizer : public Symbolizer {
public:
    AtosSymbolizer();
    ~AtosSymbolizer();

    bool symbolize(CrashContext& ctx, StackFrame& frame) override;
    int priority() const noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

    void initialize(CrashContext& ctx);
};

}
