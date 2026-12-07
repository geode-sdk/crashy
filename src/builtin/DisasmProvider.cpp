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

DisasmProvider::DisasmProvider(DisasmOptions options) : m_impl(std::make_unique<Impl>(options)) {}

DisasmProvider::~DisasmProvider() = default;

void DisasmProvider::provide(CrashContext& ctx, ReportBuilder& report) {
    if (ctx.exception.kind == ExceptionKind::IllegalInstruction) {
        // no point in disassembling what's invalid
        return;
    }

    auto address = ctx.exception.instructionAddress;
    auto result = m_impl->disassemble(address);
    if (!result) {
        CRASHY_DEBUG_LOG("Failed to disassemble code: {}", result.unwrapErr());
        return;
    }

    auto& output = result.unwrap();
    std::string text;

    auto image = ctx.imageFor(address);
    // if (image) {
    //     text += fmt::format("{}:\n", image->shortName());
    // }

    for (auto& ins : output.instructions) {
        if (ins.address == address) {
            text += " > ";
        } else {
            text += "   ";
        }

        std::string_view desc{ins.description};
        if (desc.empty()) {
            desc = "???";
        }

        text += fmt::format("{}: {}\n", ctx.prettyAddress(ins.address), desc);
    }

    report.addSection(SectionOrder::Disassembly, "Disassembly", text);
}

}

#endif
