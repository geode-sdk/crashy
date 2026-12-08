#include <crashy/builtin/windows/PEExportSymbolizer.hpp>
#include <crashy/util/Memory.hpp>
#include <crashy/util/Function.hpp>
#include <crashy/util/Demangle.hpp>
#include <asp/ptr/BoxedString.hpp>
#include <Windows.h>

#ifdef CRASHY_DISASM
# include <builtin/DisasmImplX64.hpp>
#endif

namespace crashy {

struct Export {
    uint32_t m_functionRva = 0;
    uint32_t m_symbolRva = 0;
    asp::BoxedString m_symbol;

    Address function(Address base) const {
        return base.add(m_functionRva);
    }

    const char* rawSymbol(Address base) const {
        if (m_symbolRva == 0) return nullptr;
        return base.add(m_symbolRva).ptr<const char>();
    }

    asp::BoxedString symbol(Demangler& demangler, Address base) {
        if (m_symbolRva == 0) return {};
        if (!m_symbol.empty()) return m_symbol;

        auto raw = this->rawSymbol(base);
        m_symbol = demangler.demangleBoxed(raw);
        return m_symbol;
    }
};

struct CachedModuleExports {
    std::vector<Export> m_exports;
    // Note: this has rvas, not absolute addresses
    std::vector<AddressRange> m_executableSections;
    Address m_base;

    bool empty() const {
        return m_exports.empty();
    }

    void initialize(Address base);
    // Binary search to find export at exact rva (not absolute address!!!)
    Export* findFunctionByRva(uint32_t rva);
    // Same thing but the address may not be the start of the function and instead be inside
    // Less precise
    Export* findFunctionByRvaInside(uint32_t rva);

    std::optional<AddressRange> findSectionByRva(uint32_t rva);
};

void CachedModuleExports::initialize(Address base) {
    m_base = base;

    auto header = safeRead(base.ptr<IMAGE_DOS_HEADER>());
    if (!header) return;

    // if header is safe to read, assume the rest of the image probably is too
    if (header->e_magic != IMAGE_DOS_SIGNATURE) return;

    auto ntHeader = base.add(header->e_lfanew).ptr<IMAGE_NT_HEADERS>();
    auto& fileHeader = ntHeader->FileHeader;
    auto& exportDir = ntHeader->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];

    if (exportDir.Size == 0) return;


    // find all executable sections
    for (size_t i = 0; i < fileHeader.NumberOfSections; i++) {
        auto section = IMAGE_FIRST_SECTION(ntHeader) + i;
        if ((section->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) continue;

        auto vsize = std::max(section->Misc.VirtualSize, section->SizeOfRawData);
        m_executableSections.push_back(AddressRange{section->VirtualAddress, vsize});
    }
    std::ranges::sort(m_executableSections, std::less{}, &AddressRange::low);


    auto exports = base.add(exportDir.VirtualAddress).ptr<IMAGE_EXPORT_DIRECTORY>();
    auto functions = base.add(exports->AddressOfFunctions).ptr<DWORD>();
    auto names = base.add(exports->AddressOfNames).ptr<DWORD>();
    auto nameOrdinals = base.add(exports->AddressOfNameOrdinals).ptr<WORD>();

    for (size_t i = 0; i < exports->NumberOfFunctions; i++) {
        auto rva = functions[i];
        m_exports.push_back(Export {
            .m_functionRva = rva,
        });
    }

    for (size_t i = 0; i < exports->NumberOfNames; i++) {
        auto nameRva = names[i];
        auto eatIndex = nameOrdinals[i];

        // note that the function we want is not functions[i] but rather functions[eatIndex]
        auto& e = m_exports[eatIndex];
        e.m_symbolRva = nameRva;
    }

    // remove bad ones
    std::erase_if(m_exports, [&](Export& e) {
        auto rva = e.m_functionRva;
        for (auto& s : m_executableSections) {
            if (s.contains(rva)) {
                return false;
            }
        }
        return true; // not executable
    });

    // sort exports
    std::ranges::sort(m_exports, std::less{}, &Export::m_functionRva);
}

std::optional<AddressRange> CachedModuleExports::findSectionByRva(uint32_t rva) {
    // find the first section with lower or equal base
    auto it = std::ranges::upper_bound(m_executableSections, Address{rva}, std::less{}, &AddressRange::low);
    if (it == m_executableSections.begin()) {
        return std::nullopt;
    }

    --it;
    if (it->contains(rva)) {
        return *it;
    }

    return std::nullopt;
}

Export* CachedModuleExports::findFunctionByRva(uint32_t rva) {
    auto it = std::ranges::lower_bound(m_exports, rva, std::less{}, &Export::m_functionRva);
    if (it == m_exports.end() || it->m_functionRva != rva) {
        return nullptr;
    }

    return &*it;
}

#ifdef CRASHY_DISASM
static size_t tryFindFunctionBounds(Address start, size_t limit) {
    Address end = start.add(limit);
    Address pos = start;

    X64Disassembler disassembler;

    ZydisDecodedInstruction inst;
    ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];

    std::optional<Address> firstInt3InRun;
    size_t currentInt3s = 0;

    while (pos < end) {
        if (!disassembler.decodeRaw(inst, ops, pos, end.sub(pos))) {
            // bad assembly or unreadable memory, fail immediately
            return 0;
        }

        // if we hit an int3 there's a good chance this is the end of the function, but don't halt yet
        if (inst.mnemonic == ZYDIS_MNEMONIC_INT3) {
            currentInt3s++;
            if (currentInt3s == 1) {
                firstInt3InRun = pos;
            }
        } else if (currentInt3s != 0) {
            // not an int3 but the previous one was. rarely this can be a genuine int3, but more likely we've simply reached other function / some data
            currentInt3s = 0;

            if (pos.isAlignedTo(16)) {
                // int3 followed by a non-int3 instruction aligned to 0x10,
                // the most likely guess is there was exactly one int3 instruction as padding between two functions, so make the guess here
                return firstInt3InRun->sub(start);
            } else {
                // genuine int3 in the middle of code followed by a normal instruction, weird but continue scanning
            }
        }

        if (currentInt3s >= 2) {
            // two int3s in a row - almost certainly padding between functions so we can be confident in our guess
            return firstInt3InRun->sub(start);
        }

        pos = pos.add(inst.length);
    }

    // conclude the entire function is okay
    return limit;
}
#endif

Export* CachedModuleExports::findFunctionByRvaInside(uint32_t rva) {
    // find the first function with lower or equal rva
    auto it = std::ranges::upper_bound(m_exports, rva, std::less{}, &Export::m_functionRva);
    if (it == m_exports.begin()) {
        return nullptr;
    }

    auto nextIt = it;
    auto& candidate = *(--it);
    size_t distanceFromCandidate = rva - candidate.m_functionRva;

    if (distanceFromCandidate == 0) {
        // exact match
        return &candidate;
    }

#ifdef CRASHY_DISASM
    // find the next symbol that goes after this one
    std::optional<size_t> limit;
    if (nextIt != m_exports.end()) {
        // if there's a next symbol, limit scan to the start of that symbol
        auto& nextExport = *nextIt;
        limit = nextExport.m_functionRva - candidate.m_functionRva;
    }

    if (!limit) {
        // no limit - scan until section end
        if (auto section = this->findSectionByRva(candidate.m_functionRva)) {
            limit = std::min<size_t>(section->high.sub(candidate.m_functionRva), 0x4000);
        }
    }

    size_t lim = limit.value_or(0x1000);
    // don't scan too much after the rva
    lim = std::min<size_t>(lim, distanceFromCandidate + 32);

    auto candidateSize = tryFindFunctionBounds(candidate.function(m_base), lim);
    if (candidateSize == 0) {
        return nullptr;
    }

    if (distanceFromCandidate >= candidateSize) {
        return nullptr;
    }

    return &candidate;
#else
    return nullptr;
#endif
}

// PEExportSymbolizer


struct PEExportSymbolizer::Impl {
    std::unordered_map<Address, CachedModuleExports> m_modules;
    Demangler m_demangler;

    CachedModuleExports& getModule(Address base);
};

PEExportSymbolizer::PEExportSymbolizer() : m_impl(std::make_unique<Impl>()) {
    m_impl->m_demangler.setOptions(DemanglerOptions {
        .isClass = false,
        .brief = true,
    });
}

PEExportSymbolizer::~PEExportSymbolizer() {}


CachedModuleExports& PEExportSymbolizer::Impl::getModule(Address base) {
    auto it = m_modules.find(base);
    if (it != m_modules.end()) {
        return it->second;
    }

    auto [newIt, _] = m_modules.emplace(base, CachedModuleExports{});
    newIt->second.initialize(base);
    return newIt->second;
}

bool PEExportSymbolizer::symbolize(CrashContext& ctx, StackFrame& frame) {
    auto image = frame.image;
    if (!image) return false;

    auto& module = m_impl->getModule(image->base);
    if (module.empty()) return false;

    Export* exp = nullptr;
    if (auto start = crashy::findFunctionStart(frame.address)) {
        CRASHY_ASSERT(image->contains(*start));
        exp = module.findFunctionByRva(image->relative(*start));
    } else {
        // This function is not in the pdata or custom function tables, which means we don't have reliable function boundaries
        exp = module.findFunctionByRvaInside(image->relative(frame.address));
    }

    if (!exp) return false;

    auto functionAddress = exp->function(image->base);
    auto symbol = exp->symbol(m_impl->m_demangler, image->base);
    if (symbol.empty()) return false;

    frame.symbol = symbol;
    frame.offset = frame.address.sub(functionAddress);

    return true;
}

int PEExportSymbolizer::priority() const noexcept {
    // Less reliable than dbghelp
    return Priority::Lowest;
}

}
