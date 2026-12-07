#pragma once
#include <crashy/CrashHandler.hpp>
#include "util/PriorityVector.hpp"
#include "core/PlatformBackend.hpp"
#include "core/RawCrash.hpp"
#include <asp/sync/SpinLock.hpp>
#include <asp/iter.hpp>

namespace crashy {

enum class HandlerState {
    Idle,
    Handling,
    Minimal,
};

struct Config {
    std::vector<ExceptionKind> m_caughtExceptions;
    PriorityVector<Symbolizer> m_symbolizers;
    PriorityVector<ExceptionClassifier> m_exceptionClassifiers;
    PriorityVector<PreCaptureHook> m_preCaptureHooks;
    PriorityVector<ImageClassifier> m_imageClassifiers;
    PriorityVector<InfoProvider> m_infoProviders;
    PriorityVector<Sink> m_sinks;

    bool shouldCatch(ExceptionKind kind) const {
        return m_caughtExceptions.empty() || asp::iter::contains(m_caughtExceptions, kind);
    }
};

class CrashHandler::Impl {
public:
    Impl();

    static Impl* get() {
        return CrashHandler::get()->m_impl.get();
    }

    /// Used to early return from a handler if an exception should not be caught
    /// On return of `true` this will set the reentrancy variable inside the RawCrash.
    bool shouldCatch(RawCrash& raw);

    /// Called when a crash happens. This is fully synchronous and thus should be called from the thread that handles the crash.
    /// Some platforms handle the crash on the same thread where it occurred, so it shall be called inline there.
    void onCrash(const RawCrash& raw, const RawCrash* initial = nullptr);

    void initializeContext(CrashContext& ctx, const RawCrash& raw);
    void process(CrashContext& ctx, bool minimal, const RawCrash* initialCrash);
    void postProcess(CrashContext& ctx);

    std::shared_ptr<Config> config() {
        return *m_config.lock();
    }

    template <typename F> requires std::invocable<F, Config&>
    std::shared_ptr<Config> configRcu(F&& f) {
        auto current = *m_config.lock();
        while (true) {
            // don't hold the lock for long, do a quick shared_ptr copy and unlock
            auto cloned = std::make_shared<Config>(*current);
            f(*cloned);

            auto lock = m_config.lock();
            if (lock->get() != current.get()) {
                // someone else just modified the config, loop again
                current = *lock;
                continue;
            }

            *lock = cloned;
            return cloned;
        }
    }

    asp::SpinLock<std::shared_ptr<Config>> m_config;
    std::unique_ptr<PlatformBackend> m_backend;

    struct ConcurrencyState {
        HandlerState state = HandlerState::Idle;
        uint64_t handlingThread = 0;
    };
    asp::SpinLock<ConcurrencyState> m_concurrency;
};

}
