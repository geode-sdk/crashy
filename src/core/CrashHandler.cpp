#include <crashy/CrashHandler.hpp>
#include <crashy/Report.hpp>
#include <asp/sync/SpinLock.hpp>
#include <util/debug.hpp>
#include <util/thread.hpp>
#include <crashy/builtin/DisasmProvider.hpp>
#include "CrashHandlerImpl.hpp"

namespace crashy {

// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
static asp::SpinLock<CrashHandler*> g_handler;

struct StackOverflowGuard {
    ~StackOverflowGuard() {
        if (!m_data) return;
        CrashHandler::Impl::get()->m_backend->freeStackOverflowStack(m_data);
    }

    void* m_data = nullptr;
};
static thread_local StackOverflowGuard g_guard;

CrashHandler::CrashHandler(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

static void installDefaultProviders(CrashHandler& handler) {
#ifdef CRASHY_DISASM
    handler.addInfoProvider(new DisasmProvider());
#endif
}

static auto createBackend(auto self, HandlerPreset preset) {
    auto backend = createPlatformBackend();
    backend->setup();
    if (preset == HandlerPreset::Default) {
        installDefaultProviders(*self);
        backend->installDefaultProviders(*self);
    }
    return backend;
}

CrashHandler* CrashHandler::create(HandlerPreset preset) {
    auto lock = g_handler.lock();
    if (*lock) {
        return *lock;
    }

    auto handler = new CrashHandler(std::make_unique<Impl>());
    handler->m_impl->m_backend = createBackend(handler, preset);

    *lock = handler;
    return handler;
}

CrashHandler* CrashHandler::get() {
    return *g_handler.lock();
}

Result<> CrashHandler::install() {
    return m_impl->m_backend->install();
}

Result<> CrashHandler::enableStackOverflowGuard() {
    if (g_guard.m_data) return Ok();

    auto result = m_impl->m_backend->enableStackOverflowGuard();
    if (result.isErr()) {
        return Err(std::move(result).unwrapErr());
    }

    g_guard.m_data = result.unwrap();
    return Ok();
}

void CrashHandler::triggerCrash(UserException info) {
    m_impl->m_backend->triggerCrash(std::move(info));
}

CrashHandler::Impl::Impl() {
    m_config.lock() = std::make_shared<Config>();
}

bool CrashHandler::Impl::shouldCatch(RawCrash& raw) {
    auto config = this->config();

    // Crashy does not allow concurrent crashes, so if a crash is already being handled, just freeze this thread forever
    auto currentThread = getThreadId();
    auto concurrency = m_concurrency.lock();
    bool firstCrash = concurrency->state == HandlerState::Idle;

    if (firstCrash) {
        // if this is the first crash, it may be ignored if disabled. secondary crash is never ignored
        if (!config->shouldCatch(raw.kind)) {
            return false;
        }

        CRASHY_ASSERT(concurrency->handlingThread == 0);
        concurrency->state = HandlerState::Handling;
        raw.reentrancy = 1;
        return true;
    }

    raw.reentrancy = 2;

    // otherwise this is a secondary crash, which can mean two things:
    // 1. an unrelated exception happened in another thread
    // 2. the crash handler itself crashed while handling that crash
    // we must carefully distinguish those 2 cases
    if (concurrency->handlingThread == currentThread) {
        if (concurrency->state == HandlerState::Minimal) {
            // already at minimal, hard-crash
            crashy::breakpointOrDie();
        }

        // the handler crashed, switch to minimal
        concurrency->state = HandlerState::Minimal;
        return true;
    } else {
        // unrelated crash, freeze this thread forever
        concurrency.unlock();
        crashy::hang();
    }
}

void CrashHandler::Impl::initializeContext(CrashContext& ctx, const RawCrash& raw) {
    ctx.crashTime = asp::SystemTime::now();

    // set common exception data
    ctx.exception.kind = raw.kind;
    ctx.exception.nativeCode = raw.nativeCode;
    ctx.exception.nativeSubcode = raw.nativeSubcode;
    ctx.exception.exceptionCause = raw.exceptionCause;
    ctx.exception.instructionAddress = raw.instructionAddress;
    ctx.exception.faultAddress = raw.faultAddress;
    ctx.threadId = raw.threadId;

    // for user exceptions, override some fields
    if (raw.kind == ExceptionKind::User) {
        CRASHY_ASSERT(raw.userExceptionInfo);
        ctx.exceptionDescription = raw.userExceptionInfo->message;
        ctx.exception.userData = raw.userExceptionInfo->userData;
        ctx.exception.nativeCode = raw.userExceptionInfo->code;
    }
}

void CrashHandler::Impl::onCrash(const RawCrash& raw, const RawCrash* initial) {
    bool minimal;
    {
        auto concurrency = m_concurrency.lock();
        concurrency->handlingThread = getThreadId();
        minimal = concurrency->state == HandlerState::Minimal;
    }

    CrashContext ctx{};
    this->initializeContext(ctx, raw);

    // run pre capture hooks
    if (!minimal) {
        auto config = this->config();
        for (auto hook : config->m_preCaptureHooks) {
            hook->process(ctx);
        }
    }

    // capture and process crash
    m_backend->capture(ctx, raw, minimal ? CaptureMode::Minimal : CaptureMode::Full);
    this->process(ctx, minimal, initial);
    this->postProcess(ctx);
}

static std::string buildExceptionSection(CrashContext& ctx) {
    auto faultyModule = ctx.imageFor(ctx.exception.instructionAddress);

    auto out = fmt::format(
        "Faulty Module: {}\n"
        "Instruction Address: {}\n"
        "Exception Code: 0x{:x} ({})\n"
        "Crashed thread: {}\n",
        faultyModule ? faultyModule->name : "<unknown>",
        ctx.prettyAddress(ctx.exception.instructionAddress, true),
        ctx.exception.nativeCode, ctx.exception.kind,
        ctx.threadName
    );

    if (!ctx.exceptionDescription.empty()) {
        out += fmt::format("Exception Detail: {}\n", ctx.exceptionDescription);
    }

    return out;
}

static std::string buildStackSection(CrashContext& ctx) {
    std::string out;

    for (auto& frame : ctx.frames) {
        if (frame.isHidden()) {
            continue;
        }

        out += fmt::format("- {}\n", frame.toString());
    }

    switch (ctx.stackTruncation) {
        case StackTruncation::None: break;
        case StackTruncation::TooManyFrames: {
            out += "- <stack trace is too long, so it was truncated from here>\n";
        } break;
        case StackTruncation::UnwindFailure: {
            out += "- <stack trace is incomplete due to an unwind failure>\n";
        } break;
        case StackTruncation::Other: {
            out += "- <stack trace may be incomplete or corrupted due to an unknown reason>\n";
        } break;
    }

    return out;
}

static std::string buildRegSection(CrashContext& ctx) {
    std::string out;

    for (auto& reg : ctx.registers) {
        out += fmt::format("{}\n", reg.toString());
    }

    return out;
}

static std::string buildImageSection(CrashContext& ctx) {
    std::string out;

    for (auto& image : ctx.images.getUnchecked()) {
        out += fmt::format("- {} (0x{:x} - 0x{:x})\n", image.name, image.base, image.base + image.size);
    }

    return out;
}

static std::string buildCaptureErrorsSection(CrashContext& ctx) {
    std::string out;

    for (auto& err : ctx.processingErrors) {
        out += fmt::format("- {}\n", err);
    }

    return out;
}

static std::string buildInitialCrashSection(CrashContext& ctx, const RawCrash& crash) {
    std::string out = "The crash described above happened during the handling of another crash, which is described below:\n";

    // do a very compact summary of the crash
    auto faultyModule = ctx.imageFor(crash.instructionAddress);
    out += fmt::format(
        "Faulty Module: {}\n"
        "Instruction Address: {}\n"
        "Exception Code: 0x{:x} ({})\n"
        "Crashed thread ID: {}\n",
        faultyModule ? faultyModule->name : "<unknown>",
        ctx.prettyAddress(crash.instructionAddress, true),
        crash.nativeCode, crash.kind,
        crash.threadId
    );

    return out;
}

static std::string buildDefaultPrelude(CrashContext& ctx) {
    return fmt::format(
        "{}\n"
        "The program ran into a fatal error and crashed. Below is a report that identifies the cause of the crash.\n",
        ctx.crashTime.toString(true)
    );
}

void CrashHandler::Impl::process(CrashContext& ctx, bool minimal, const RawCrash* initialCrash) {
    auto config = this->config();

    if (!minimal) {
        for (auto c : config->m_exceptionClassifiers) {
            if (c->classify(ctx, ctx.exception)) {
                break;
            }
        }

        for (auto& image : ctx.images.getUncheckedMutableUnsafe()) {
            for (auto c : config->m_imageClassifiers) {
                c->classify(ctx, image);
            }
        }

        for (auto& frame : ctx.frames) {
            for (auto s : config->m_symbolizers) {
                if (s->symbolize(ctx, frame)) {
                    break;
                }
            }
        }
    }

    ReportBuilder builder{ctx};
    builder.setMinimal(minimal);

    // set default prelude, which can be overriden by a provider
    builder.setPrelude(buildDefaultPrelude(ctx));

    // add default report sections
    builder.addSection(SectionOrder::Exception, "Exception Information", buildExceptionSection(ctx));
    builder.addSection(SectionOrder::Stack, "Stack trace", buildStackSection(ctx));
    builder.addSection(SectionOrder::Registers, "Register states", buildRegSection(ctx));

    if (minimal && initialCrash) {
        builder.addSection(SectionOrder::OriginalCrash, "Initial crash", buildInitialCrashSection(ctx, *initialCrash));
    }

#ifdef CRASHY_DEBUG
    builder.addSection(SectionOrder::Images, "Loaded Images", buildImageSection(ctx));
#endif

    // run custom providers
    if (!minimal) {
        for (auto i : config->m_infoProviders) {
            i->provide(ctx, builder);
        }
    }

    // add degraded flags and handling errors
    bool degradedStack = ctx.stackTruncation != StackTruncation::None && ctx.stackTruncation != StackTruncation::TooManyFrames;
    bool processingErrors = !ctx.processingErrors.empty();
    bool degraded = degradedStack || processingErrors;
    builder.setDegraded(degraded);

    if (processingErrors) {
        builder.addSection(SectionOrder::CaptureErrors, "Errors during handling", buildCaptureErrorsSection(ctx));
    }

    auto report = std::move(builder).build();

    bool anySinks = false;
    if (!minimal) {
        for (auto s : config->m_sinks) {
            s->process(report);
            anySinks = true;
        }
    }

    if (!anySinks) {
        // call fallback sink
        m_backend->fallbackSink(report);
    }
}

void CrashHandler::Impl::postProcess(CrashContext& ctx) {
    m_backend->terminate(ctx);
}

void CrashHandler::setCaughtExceptions(std::span<const ExceptionKind> kinds) {
    m_impl->configRcu([&](Config& config) {
        config.m_caughtExceptions.assign(kinds.begin(), kinds.end());
    });
}

void CrashHandler::addSymbolizer(Symbolizer* symbolizer) {
    m_impl->configRcu([&](Config& config) {
        config.m_symbolizers.insert(symbolizer);
    });
}

void CrashHandler::addExceptionClassifier(ExceptionClassifier* classifier) {
    m_impl->configRcu([&](Config& config) {
        config.m_exceptionClassifiers.insert(classifier);
    });
}

void CrashHandler::addPreCaptureHook(PreCaptureHook* hook) {
    m_impl->configRcu([&](Config& config) {
        config.m_preCaptureHooks.insert(hook);
    });
}

void CrashHandler::addImageClassifier(ImageClassifier* classifier) {
    m_impl->configRcu([&](Config& config) {
        config.m_imageClassifiers.insert(classifier);
    });
}

void CrashHandler::addInfoProvider(InfoProvider* provider) {
    m_impl->configRcu([&](Config& config) {
        config.m_infoProviders.insert(provider);
    });
}

void CrashHandler::addSink(Sink* sink) {
    m_impl->configRcu([&](Config& config) {
        config.m_sinks.insert(sink);
    });
}

void triggerCrash(UserException info) {
    auto h = CrashHandler::get();
    h ? h->triggerCrash(std::move(info)) : std::abort();
}

}
