#include <crashy/builtin/DisasmProvider.hpp>
#include <crashy/util/Platform.hpp>
#include <crashy/Report.hpp>

#ifdef CRASHY_DISASM

#if defined(CRASHY_ARCH_X64)
# include "DisasmImplX64.hpp"
#elif defined(CRASHY_ARCH_ARM64)
# include "DisasmImplArm64.hpp"
#else
# error Unsupported architecture for disasm
#endif

namespace crashy {

struct DisasmProvider::Impl final : DisassemblerImpl {
    using DisassemblerImpl::DisassemblerImpl;

    DisasmOptions m_options;
};

DisasmProvider::DisasmProvider(DisasmOptions&& options) : m_impl(std::make_unique<Impl>()) {
    m_impl->m_options = std::move(options);
}

DisasmProvider::~DisasmProvider() = default;

void DisasmProvider::provide(CrashContext& ctx, ReportBuilder& report) {
    m_impl->setContext(&ctx);

    auto address = ctx.exception.instructionAddress;
    auto result = m_impl->disassembleWindow(address, m_impl->m_options.instructionsBefore, m_impl->m_options.instructionsAfter);
    if (!result) {
        CRASHY_DEBUG_LOG("Failed to disassemble code: {}", result.unwrapErr());
        return;
    }

    auto& output = result.unwrap();
    if (output.instructions.empty()) {
        CRASHY_DEBUG_LOG("No instructions disassembled");
        return;
    }

    std::string text;

    // auto image = ctx.imageFor(address);
    // if (image) {
    //     text += fmt::format("{}:\n", image->shortName());
    // }

    for (auto& ins : output.instructions) {
        if (ins.address == address) {
            text += " > ";
        } else {
            text += "   ";
        }

        std::string desc{ins.description};
        if (desc.empty()) {
            desc = fmt::format("???? ({})", m_impl->formatRawInstruction(ins.raw));
        }

        text += fmt::format("{}: {}\n", ctx.prettyAddress(ins.address), desc);
    }

    report.addSection(SectionOrder::Disassembly, "Disassembly", text);
}

}

#endif
