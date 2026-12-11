#pragma once
#include "DisasmCommon.hpp"
#include <crashy/util/Memory.hpp>
#include <Zydis/Zydis.h>
#include <deque>

#ifndef CRASHY_ARCH_X64
# error Unsupported architecture for x64 disasm
#endif

namespace crashy {

struct X64Disassembler : Disassembler {
    using Disassembler::decode;

    X64Disassembler() {
        ZydisFormatterInit(&m_formatter, ZYDIS_FORMATTER_STYLE_INTEL);
        ZydisDecoderInit(&m_dec, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);

        auto hook = (const void*)&X64Disassembler::formatAddressAbsHook;
        ZydisFormatterSetHook(&m_formatter, ZYDIS_FORMATTER_FUNC_PRINT_ADDRESS_ABS, &hook);
        m_origFormatAddressAbs = (ZydisFormatterFunc)hook;
    }

    std::optional<RawInstruction> readRawInstruction(Address address, size_t maxRead = MAX_INSTRUCTION_SIZE) override {
        RawInstruction raw{};
        size_t readSize = std::min<size_t>(maxRead, MAX_INSTRUCTION_SIZE);

        while (readSize > 0) {
            if (safeRead(address, raw.bytes.data(), readSize)) {
                break;
            }
            readSize -= 1;
        }

        if (readSize == 0) {
            // failed to read any bytes from that address
            return std::nullopt;
        }

        raw.length = readSize;
        return raw;
    }

    std::optional<Instruction> decode(Address pos, const RawInstruction& raw, bool dry = false) override {
        if (dry) {
            // if dry is enabled we can use a cached length
            auto it = m_instructionLengths.find(pos);
            if (it != m_instructionLengths.end()) {
                return makeRaw(pos, raw, it->second);
            }
        }

        ZydisDecodedInstruction inst;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        if (!this->decodeRaw(inst, ops, raw)) {
            return std::nullopt;
        }

        m_instructionLengths[pos] = inst.length;

        if (dry) {
            return makeRaw(pos, raw, inst.length);
        }

        char text[512];
        if (ZYAN_FAILED(ZydisFormatterFormatInstruction(
            &m_formatter,
            &inst,
            ops,
            inst.operand_count_visible,
            text,
            sizeof(text),
            pos,
            this
        ))) {
            return makeRaw(pos, raw, inst.length);
        }

        return Instruction {
            .address = pos,
            .description = text,
            .raw = RawInstruction {
                .bytes = raw.bytes,
                .length = inst.length,
            },
        };
    }

    Result<DisassemblerOutput> disassembleWindow(Address anchor, size_t instBefore, size_t instAfter) override {
        auto funcStartOpt = findFunctionStart(anchor);
        if (!funcStartOpt) {
            funcStartOpt = this->findStartHeuristic(anchor, instBefore);
        }

        // if we cannot find the function start, only disasm the instructions at and after the anchor
        auto funcStart = funcStartOpt.value_or(anchor);

        std::vector<Instruction> out;

        // decode *all* instructions before the anchor
        auto before = decodeNInstructionsBetween(funcStart, anchor, instBefore);
        out.insert_range(out.end(), before);

        // decode instructions at and after the anchor
        Address pos = anchor;
        for (size_t i = 0; i < instAfter; i++) {
            auto rawInst = this->readRawInstruction(pos);
            if (!rawInst) {
                break;
            }

            auto inst = this->decode(pos, *rawInst);
            if (inst) {
                // valid instruction
                pos += inst->raw.length;
                out.push_back(std::move(inst.value()));
            } else {
                // invalid instruction, add raw bytes and halt
                out.push_back(Instruction {
                    .address = pos,
                    .raw = *rawInst,
                });

                break;
            }
        }

        return Ok(DisassemblerOutput {
            .instructions = std::move(out),
        });
    }

    std::string formatRawInstruction(const RawInstruction& raw) override {
        std::string out;

        for (uint8_t i = 0; i < raw.length; i++) {
            out += fmt::format("{:02x} ", raw.bytes[i]);
        }

        if (!out.empty()) {
            out.pop_back();
        }

        return out;
    }

    bool decodeRaw(ZydisDecodedInstruction& inst, ZydisDecodedOperand (&ops)[ZYDIS_MAX_OPERAND_COUNT], Address address, size_t limit = MAX_INSTRUCTION_SIZE) {
        auto rawInst = this->readRawInstruction(address, limit);
        if (!rawInst) {
            return false;
        }

        return decodeRaw(inst, ops, *rawInst);
    }

    bool decodeRaw(ZydisDecodedInstruction& inst, ZydisDecodedOperand (&ops)[ZYDIS_MAX_OPERAND_COUNT], const RawInstruction& raw) {
        return ZYAN_SUCCESS(ZydisDecoderDecodeFull(&m_dec, raw.bytes.data(), raw.length, &inst, ops));
    }

private:
    std::unordered_map<Address, size_t> m_instructionLengths;
    ZydisFormatter m_formatter;
    ZydisDecoder m_dec;
    ZydisFormatterFunc m_origFormatAddressAbs;

    std::deque<Instruction> decodeNInstructionsBetween(Address start, Address end, size_t limit, bool dry = false) {
        std::deque<Instruction> out;
        if (limit == 0) return out;

        Address pos = start;
        while (pos < end) {
            auto inst = this->decodeNext(pos, true);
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
                if (auto fullInst = this->decode(ins.address, ins.raw, false)) {
                    ins = std::move(fullInst.value());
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
            if (pos.distance(anchor) > nBefore * MAX_INSTRUCTION_SIZE) {
                break;
            }
        }

        return std::nullopt;
    }

    static ZyanStatus formatAddressAbsHook(
        const ZydisFormatter* fmt, ZydisFormatterBuffer* buf, ZydisFormatterContext* zctx
    ) {
        auto* self = static_cast<X64Disassembler*>(zctx->user_data);
        auto crashContext = self->m_ctx;
        if (!crashContext) {
            return self->m_origFormatAddressAbs(fmt, buf, zctx);
        }

        // Format an absolute address in an instruction (e.g.) call 0x12345678 to use custom images / symbols
        // TODO: in the future we may want to use symbols, but it requires some extra work. right now just do image + offset
        ZyanU64 abs = 0;
        if (ZYAN_FAILED(ZydisCalcAbsoluteAddress(zctx->instruction, zctx->operand, zctx->runtime_address, &abs))) {
            return self->m_origFormatAddressAbs(fmt, buf, zctx);
        }

        auto formatted = crashContext->prettyAddress(abs);
        ZYAN_CHECK(ZydisFormatterBufferAppend(buf, ZYDIS_TOKEN_ADDRESS_ABS));
        ZyanString* str;
        ZYAN_CHECK(ZydisFormatterBufferGetString(buf, &str));
        ZyanStringView view;
        ZYAN_CHECK(ZyanStringViewInsideBufferEx(&view, formatted.c_str(), formatted.size()));
        return ZyanStringAppend(str, &view);
    }

    Instruction makeRaw(Address address, const RawInstruction& raw, uint8_t size) {
        return Instruction {
            .address = address,
            .raw = RawInstruction {
                .bytes = raw.bytes,
                .length = size,
            }
        };
    }
};

using DisassemblerImpl = X64Disassembler;

}
