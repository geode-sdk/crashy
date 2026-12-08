#pragma once
#include <crashy/util/Platform.hpp>
#include <crashy/Extensions.hpp>

namespace crashy {

/// An exception classifier that reads the '[anon:abort message]' map to get the abort message
class CRASHY_DLL AndroidAbortClassifier : public ExceptionClassifier {
public:
    bool classify(CrashContext& ctx, ExceptionInfo& info) override;
    int priority() const noexcept override;
};

}
