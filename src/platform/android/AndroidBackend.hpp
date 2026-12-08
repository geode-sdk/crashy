#pragma once
#include <core/PlatformBackend.hpp>
#include <platform/linux/LinuxBackend.hpp>
#include <unwindstack/Maps.h>
#include <unwindstack/Memory.h>

namespace crashy {

class AndroidBackend final : public LinuxBackend {
public:
    void installDefaultProviders(CrashHandler& handler) override;
    void addUnwindHook(AndroidUnwindHook* hook);
    unwindstack::LocalMaps* maps() const;

protected:
    std::shared_ptr<unwindstack::Memory> m_memory;
    std::unique_ptr<unwindstack::LocalMaps> m_maps;
    std::vector<AndroidUnwindHook*> m_unwindHooks;

    void capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) override;
    void buildRawBacktrace(RawCrash& crash) override;
    void captureImages(CrashContext& ctx) override;
    void captureStack(CrashContext& ctx, const RawCrash& raw, CaptureMode mode, uint8_t skipFrames) override;
    void fallbackSink(const CrashReport& report) override;
};


}
