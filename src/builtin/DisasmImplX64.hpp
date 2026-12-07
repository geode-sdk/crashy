#pragma once
#include "DisasmCommon.hpp"
#include <crashy/util/Memory.hpp>
#include <Zydis/Zydis.h>
#include <deque>

namespace crashy {

struct DisasmProvider::Impl final : Disassembler {
    Impl(DisasmOptions opts) : m_options(opts) {
        ZydisFormatterInit(&m_formatter, ZYDIS_FORMATTER_STYLE_INTEL);
        ZydisDecoderInit(&m_dec, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
    }

    Result<DisassemblerOutput> disassemble(Address anchor) override {
        auto funcStartOpt = findFunctionStart(anchor);
        if (!funcStartOpt) {
            funcStartOpt = this->findStartHeuristic(anchor, m_options.instructionsBefore);
        }

        // if we cannot find the function start, only disasm the instructions at and after the anchor
        auto funcStart = funcStartOpt.value_or(anchor);

        std::vector<Instruction> out;

        // decode *all* instructions before the anchor
        auto before = decodeNInstructionsBetween(funcStart, anchor, m_options.instructionsBefore);
        out.insert_range(out.end(), before);

        // decode instructions at and after the anchor
        Address pos = anchor;
        for (size_t i = 0; i < m_options.instructionsAfter; i++) {
            auto inst = decodeNext(pos);
            if (!inst) break;

            out.push_back(std::move(inst.value()));
        }

        return Ok(DisassemblerOutput {
            .instructions = std::move(out),
        });
    }

private:
    DisasmOptions m_options;
    std::unordered_map<Address, size_t> m_instructionLengths;
    ZydisFormatter m_formatter;
    ZydisDecoder m_dec;

    std::optional<Instruction> decodeNext(Address& posCursor, bool dry = false) {
        auto pos = posCursor;

        if (dry) {
            // if dry is enabled we can use a cached length
            auto it = m_instructionLengths.find(posCursor);
            if (it != m_instructionLengths.end()) {
                posCursor += it->second;
                return Instruction {
                    .address = pos,
                };
            }
        }

        uint8_t buf[16];
        size_t readSize = 15;

        while (readSize > 0) {
            if (safeRead(pos, buf, readSize)) {
                break;
            }
            readSize -= 1;
        }

        if (readSize == 0) {
            // failed to read any bytes from that address
            return std::nullopt;
        }

        ZydisDecodedInstruction inst;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        if (ZYAN_FAILED(ZydisDecoderDecodeFull(&m_dec, buf, readSize, &inst, ops))) {
            return std::nullopt;
        }

        posCursor += inst.length;
        m_instructionLengths[pos] = inst.length;

        if (dry) {
            return Instruction {
                .address = pos,
            };
        }

        char text[256];
        if (ZYAN_FAILED(ZydisFormatterFormatInstruction(
            &m_formatter,
            &inst,
            ops,
            inst.operand_count_visible,
            text,
            sizeof(text),
            pos,
            nullptr
        ))) {
            return std::nullopt;
        }

        return Instruction {
            .address = pos,
            .description = text,
        };
    }

    std::deque<Instruction> decodeNInstructionsBetween(Address start, Address end, size_t limit, bool dry = false) {
        std::deque<Instruction> out;
        if (limit == 0) return out;

        Address pos = start;
        while (pos < end) {
            auto inst = decodeNext(pos, true);
            if (!inst) break;

            // add this instruction to ring buffer
            out.push_back(std::move(inst.value()));
            // pop oldest instruction if over the limit
            if (out.size() > limit) {
                out.pop_front();
            }
        }

        if (pos != end) {
            // 'end' is known to likely be a good instruction boundary
            // if decoding doesn't land there, it means we are decoding bogus stuff
            return {};
        }

        // after a successful dry run, get the actual instructions with descriptions
        if (!dry) {
            for (auto& ins : out) {
                Address pos = ins.address;
                if (auto full = decodeNext(pos, false)) {
                    ins = std::move(full.value());
                }
            }
        }

        return out;
    }

    /// attempts to find a valid address, where there are exactly `nBefore` valid instructions between that address and `anchor`
    /// this is a brute-force heuristic, and it especially may not work in short functions, but it is the best-effort
    /// algorithm used when there's no info accessible about real function boundaries
    std::optional<Address> findStartHeuristic(Address anchor, size_t nBefore) {
        if (nBefore == 0) {
            return std::nullopt;
        }

        Address pos = anchor.sub(1);
        while (true) {
            // decode all instructions between 'pos' and 'anchor'
            // if they all are valid instructions and we reached the needed amount, we can return
            auto instructions = decodeNInstructionsBetween(pos, anchor, nBefore, true);
            if (instructions.size() == nBefore) {
                return pos;
            }

            pos = pos.sub(1);

            // stop if we went too far and found nothing
            if (pos.distance(anchor) > nBefore * 15) {
                break;
            }
        }

        return std::nullopt;
    }
};

}
