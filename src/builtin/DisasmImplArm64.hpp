#pragma once
#include "DisasmCommon.hpp"
#include <crashy/util/Memory.hpp>
#include <disarm64.h>

namespace crashy {

static constexpr size_t INST_SIZE = 4;

struct Arm64Disassembler final : Disassembler {
    Arm64Disassembler(DisasmOptions opts) : m_options(opts) {}

    Result<DisassemblerOutput> disassemble(Address anchor) override {
        // refuse if the address is unaligned
        if (anchor.value % INST_SIZE != 0) {
            return Err(ErrorKind::InvalidInput);
        }

        std::vector<Instruction> out;

        auto startAddr = anchor.sub(INST_SIZE * m_options.instructionsBefore);
        auto endAddr = anchor.add(INST_SIZE * m_options.instructionsAfter);

        for (auto pos = startAddr; pos < endAddr; pos = pos.add(INST_SIZE)) {
            auto inst = decodeNext(pos);
            out.push_back(std::move(inst).value_or(Instruction{pos, ""}));
        }

        return Ok(DisassemblerOutput{std::move(out)});
    }

private:
    DisasmOptions m_options;

    std::optional<Instruction> decodeNext(Address pos) {
        auto value = safeRead(pos.ptr<uint32_t>());
        if (!value) return std::nullopt;

        Da64Inst inst;
        da64_decode(*value, &inst);

        if (inst.mnem == DA64I_UNKNOWN) {
            return std::nullopt;
        }

        char buf[256];
        da64_format(&inst, buf);

        return Instruction{pos, buf};
    }
};

struct DisasmProvider::Impl final : Arm64Disassembler {
    using Arm64Disassembler::Arm64Disassembler;
};

}
