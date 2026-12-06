#pragma once
#include <crashy/Extensions.hpp>

namespace crashy {

/// An exception classifier that reads the '[anon:abort message]' map to get the abort message
class AndroidAbortClassifier : public ExceptionClassifier {
public:
    bool classify(CrashContext& ctx, ExceptionInfo& info) noexcept override;
    int priority() const noexcept override;
};

}
