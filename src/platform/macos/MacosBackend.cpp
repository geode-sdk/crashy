#include <platform/apple/AppleBackend.hpp>
#include <crashy/builtin/macos/AtosSymbolizer.hpp>

namespace crashy {

class MacosBackend : public AppleBackend {
public:
    void installDefaultProviders(CrashHandler& handler) override {
        AppleBackend::installDefaultProviders(handler);
        handler.addSymbolizer(new AtosSymbolizer());
    }
};

std::unique_ptr<PlatformBackend> createPlatformBackend() {
    return std::make_unique<MacosBackend>();
}

}
