#pragma once
#include <crashy/builtin/DisasmProvider.hpp>
#include <crashy/Error.hpp>
#include <crashy/util/Function.hpp>
#include <crashy/util/Platform.hpp>

namespace crashy {

struct Instruction {
    Address address;
    std::string description;
};

struct DisassemblerOutput {
    std::vector<Instruction> instructions;
};

struct Disassembler {
    virtual Result<DisassemblerOutput> disassemble(Address anchor) = 0;
};

}
