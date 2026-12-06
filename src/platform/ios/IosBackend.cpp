#include <platform/apple/AppleBackend.hpp>

namespace crashy {

class IosBackend : public AppleBackend {};

std::unique_ptr<PlatformBackend> createPlatformBackend() {
    return std::make_unique<IosBackend>();
}

}
