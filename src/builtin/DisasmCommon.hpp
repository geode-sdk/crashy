#pragma once
#include <crashy/builtin/DisasmProvider.hpp>
#include <crashy/Error.hpp>
#include <crashy/util/Function.hpp>
#include <crashy/util/Platform.hpp>
#include <asp/ptr/BoxedString.hpp>

namespace crashy {

#if defined(CRASHY_ARCH_X86) || defined(CRASHY_ARCH_X64)
static constexpr size_t MAX_INSTRUCTION_SIZE = 15;
struct RawInstruction {
    std::array<uint8_t, MAX_INSTRUCTION_SIZE> bytes;
    uint8_t length;

    uint8_t getLength() const {
        return length;
    }
};
#elif defined(CRASHY_ARCH_ARM64)
static constexpr size_t MAX_INSTRUCTION_SIZE = 4;
struct RawInstruction {
    uint32_t value;

    uint8_t getLength() const {
        return MAX_INSTRUCTION_SIZE;
    }
};
#else
# error Unsupported architecture for disasm
#endif

struct Instruction {
    Address address;
    asp::BoxedString description;
    RawInstruction raw;
};

struct DisassemblerOutput {
    std::vector<Instruction> instructions;
};

struct Disassembler {
    virtual ~Disassembler() = default;

    /// Reads at least one raw instruction from the given absolute memory address. This may include more than one instruction.
    virtual std::optional<RawInstruction> readRawInstruction(Address address, size_t maxRead = MAX_INSTRUCTION_SIZE) = 0;
    /// Decodes a RawInstruction. If `dry` is true, `description` will not be set.
    virtual std::optional<Instruction> decode(Address pos, const RawInstruction& raw, bool dry = false) = 0;

    /// Convenience wrapper for readRawInstruction + decode
    std::optional<Instruction> decode(Address pos, bool dry = false) {
        auto raw = this->readRawInstruction(pos);
        if (!raw) return std::nullopt;

        return this->decode(pos, *raw, dry);
    }

    /// Convenience wrapper for readRawInstruction + decode as well as incrementing the address to the next instruction
    std::optional<Instruction> decodeNext(Address& pos, bool dry = false) {
        auto inst = this->decode(pos, dry);
        if (!inst) return std::nullopt;

        pos += inst->raw.getLength();
        return inst;
    }

    virtual Result<DisassemblerOutput> disassembleWindow(Address anchor, size_t instBefore, size_t instAfter) = 0;

    /// formats raw instruction bytes
    virtual std::string formatRawInstruction(const RawInstruction& raw) = 0;

    void setContext(const CrashContext* ctx) {
        m_ctx = ctx;
    }

protected:
    const CrashContext* m_ctx = nullptr;
};

}
