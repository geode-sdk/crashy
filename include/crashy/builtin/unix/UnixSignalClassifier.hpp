#pragma once
#include <crashy/util/Platform.hpp>
#include <crashy/Extensions.hpp>

namespace crashy {

/// An exception classifier for unix signals
class CRASHY_DLL UnixSignalClassifier : public ExceptionClassifier {
public:
    bool classify(CrashContext& ctx, ExceptionInfo& info) override;
    int priority() const noexcept override;
};

}
