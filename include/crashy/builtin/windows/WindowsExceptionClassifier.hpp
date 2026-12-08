#pragma once
#include <crashy/util/Platform.hpp>
#include <crashy/Extensions.hpp>

namespace crashy {

/// An exception classifier for windows exceptions. It has special handling for:
/// * C++ exceptions
/// * Access violations
/// * Wine function not found stub
class CRASHY_DLL WindowsExceptionClassifier : public ExceptionClassifier {
public:
    WindowsExceptionClassifier();
    ~WindowsExceptionClassifier();

    bool classify(CrashContext& ctx, ExceptionInfo& info) override;
    int priority() const noexcept override;
};

}
