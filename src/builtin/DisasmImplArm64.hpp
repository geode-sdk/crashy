#pragma once
#include "DisasmCommon.hpp"
#include <crashy/util/Memory.hpp>
#include <disarm64.h>

namespace crashy {

static constexpr size_t INST_SIZE = MAX_INSTRUCTION_SIZE;

struct Arm64Disassembler : Disassembler {
    using Disassembler::decode;

    Arm64Disassembler() = default;

    std::optional<RawInstruction> readRawInstruction(Address address, size_t maxRead = INST_SIZE) override {
        // refuse if the address is unaligned
        if (!address.isAlignedTo(INST_SIZE) || maxRead < INST_SIZE) {
            return std::nullopt;
        }

        auto raw = safeRead(address.ptr<uint32_t>());
        if (!raw) {
            return std::nullopt;
        }

        return RawInstruction{*raw};
    }

    std::optional<Instruction> decode(Address pos, const RawInstruction& raw, bool dry = false) override {
        Da64Inst inst;
        da64_decode(raw.value, &inst);

        if (inst.mnem == DA64I_UNKNOWN) {
            return std::nullopt;
        }

        if (dry) {
            return Instruction {
                .address = pos,
                .raw = raw,
            };
        }

        char buf[256];
        da64_format(&inst, buf);

        return Instruction {
            .address = pos,
            .description = buf,
            .raw = raw,
        };
    }

    Result<DisassemblerOutput> disassembleWindow(Address anchor, size_t instBefore, size_t instAfter) override {
        if (!anchor.isAlignedTo(INST_SIZE)) {
            return Err(ErrorKind::InvalidInput);
        }

        std::vector<Instruction> out;

        auto startAddr = anchor.sub(INST_SIZE * instBefore);
        auto endAddr = anchor.add(INST_SIZE * instAfter);

        for (auto pos = startAddr; pos < endAddr; pos += INST_SIZE) {
            auto rawInst = this->readRawInstruction(pos);
            if (!rawInst) {
                // can't read this address, just skip it
                continue;
            }

            auto inst = this->decode(pos, *rawInst);
            if (inst) {
                // valid instruction
                out.push_back(std::move(inst.value()));
            } else {
                // invalid instruction, but readable
                out.push_back(Instruction {
                    .address = pos,
                    .raw = *rawInst,
                });
            }
        }

        return Ok(DisassemblerOutput{std::move(out)});
    }

    std::string formatRawInstruction(const RawInstruction& raw) override {
        uint8_t byte1 = (raw.value >> 24) & 0xFF;
        uint8_t byte2 = (raw.value >> 16) & 0xFF;
        uint8_t byte3 = (raw.value >> 8) & 0xFF;
        uint8_t byte4 = raw.value & 0xFF;

        return fmt::format("{:02x} {:02x} {:02x} {:02x}", byte4, byte3, byte2, byte1);
    }
};

using DisassemblerImpl = Arm64Disassembler;

}
