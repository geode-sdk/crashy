#pragma once
#include <crashy/Extensions.hpp>

namespace crashy {

/// An exception classifier for windows exceptions. It has special handling for:
/// * C++ exceptions
/// * Access violations
/// * Wine function not found stub
class WindowsExceptionClassifier : public ExceptionClassifier {
public:
    bool classify(CrashContext& ctx, ExceptionInfo& info) noexcept override;
    int priority() const noexcept override;
};

}
