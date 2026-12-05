#include <crashy/CrashHandler.hpp>
#include <crashy/Report.hpp>
#include <asp/sync/SpinLock.hpp>
#include "CrashHandlerImpl.hpp"

namespace crashy {

static asp::SpinLock<CrashHandler*> g_handler;

CrashHandler::CrashHandler(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

static auto createBackend(auto self, HandlerPreset preset) {
    auto backend = createPlatformBackend();
    backend->setup();
    if (preset == HandlerPreset::Default) {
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

CrashHandler::Impl::Impl() {
    m_config.lock() = std::make_shared<Config>();
}

void CrashHandler::Impl::onCrash(const RawCrash& raw, const RawCrash* initial) noexcept {
    CrashContext ctx{};

    // set common exception data
    ctx.exception.kind = raw.kind;
    ctx.exception.nativeCode = raw.nativeCode;
    ctx.exception.nativeSubcode = raw.nativeSubcode;
    ctx.exception.instructionAddress = raw.instructionAddress;
    ctx.exception.faultAddress = raw.faultAddress;

    // TODO: handle initial crash

    bool minimal = initial != nullptr;
    m_backend->capture(ctx, raw, minimal ? CaptureMode::Minimal : CaptureMode::Full);
    this->process(ctx, minimal);
}

static std::string buildExceptionSection(CrashContext& ctx) {
    auto faultyModule = ctx.imageFor((uintptr_t)ctx.exception.instructionAddress);

    auto out = fmt::format(
        "Faulty Module: {}\n"
        "Instruction Address: {}\n"
        "Exception Code: 0x{:x} ({})\n"
        "Crashed thread: {}\n",
        faultyModule ? faultyModule->path : "<unknown>",
        ctx.prettyAddress((uintptr_t)ctx.exception.instructionAddress, true),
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
        out += fmt::format("- {}\n", frame.toString());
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

void CrashHandler::Impl::process(CrashContext& ctx, bool minimal) {
    auto config = this->config();

    if (!minimal) {
        for (auto c : config->m_exceptionClassifiers) {
            if (c->classify(ctx, ctx.exception)) {
                break;
            }
        }

        for (auto& image : ctx.images) {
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

    // add default report sections
    builder.addSection(SectionOrder::Exception, "Exception Information", buildExceptionSection(ctx));
    builder.addSection(SectionOrder::Stack, "Stack trace", buildStackSection(ctx));
    builder.addSection(SectionOrder::Registers, "Register states", buildRegSection(ctx));

    if (!minimal) {
        for (auto i : config->m_infoProviders) {
            i->provide(ctx, builder);
        }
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

}
