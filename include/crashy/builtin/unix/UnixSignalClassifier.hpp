#pragma once
#include <crashy/Extensions.hpp>

namespace crashy {

/// An exception classifier for unix signals
class UnixSignalClassifier : public ExceptionClassifier {
public:
    bool classify(CrashContext& ctx, ExceptionInfo& info) noexcept override;
    int priority() const noexcept override;
};

}
