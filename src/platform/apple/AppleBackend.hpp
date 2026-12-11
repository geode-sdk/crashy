#pragma once
#include <core/PlatformBackend.hpp>
#include <platform/unix/UnixBackend.hpp>

namespace crashy {

struct MachOModule {
    /// RVAs of all functions, offsets to module base
    std::vector<RVA> m_functionStarts;
    /// List of sections with executable code that we care about (not thunks)
    std::vector<RVARange> m_executableSections;

    bool isExecutable(RVA rva) const {
        return asp::iter::from(m_executableSections)
            .any([&](const RVARange& range) {
                return range.contains(rva);
            });
    }

    std::optional<RVA> findStart(RVA rva) const {
        if (!isExecutable(rva)) return std::nullopt;

        auto it = std::ranges::upper_bound(m_functionStarts, rva);
        if (it == m_functionStarts.begin()) return std::nullopt;
        return *(--it);
    }
};

class AppleBackend : public UnixBackend {
public:
    static AppleBackend* get();

    MachOModule const& getMachModule(Address imageBase);

protected:
    std::unordered_map<Address, MachOModule> m_modules;

    AddressRange getCurrentStackBounds() override;
    Address getPC(ucontext_t* context) override;
    Address getSP(ucontext_t* context) override;
    void buildRawBacktrace(RawCrash& crash) override;
    void captureStack(CrashContext& ctx, const RawCrash& raw, CaptureMode mode, uint8_t skipFrames) override;
    void buildRawCrash(RawCrash& crash, int signal, siginfo_t* signalInfo, ucontext_t* context) override;
    void captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) override;
    void captureRegisters(CrashContext& ctx, const ucontext_t& context) override;
    void captureImages(CrashContext& ctx) override;
    void fallbackSink(const CrashReport& report) override;

    ExceptionKind signalToExceptionKind(int signal, siginfo_t* info, ucontext_t* context) override;
    void triggerCrash(UserException info) override;


    void initModule(MachOModule& module, Address imageBase);
};


}
