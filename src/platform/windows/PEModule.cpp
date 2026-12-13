#include <crashy/module/PEModule.hpp>
#include <crashy/util/Memory.hpp>
#include <crashy/util/Function.hpp>
#include <crashy/util/Demangle.hpp>
#include <asp/ptr/BoxedString.hpp>
#include <util/ModuleCache.hpp>

#ifdef CRASHY_DISASM
# include <builtin/DisasmImplX64.hpp>
#endif

#include <Windows.h>

namespace crashy {

static ModuleCache<PEModule> g_cache;

struct Section {
    IMAGE_SECTION_HEADER* header;
    RVARange range;
    std::string name;
    bool executable = false;

    bool contains(RVA rva) const {
        return range.contains(rva);
    }

    bool operator==(const Section& other) const {
        return header == other.header;
    }

    bool operator<(const Section& other) const {
        return range.low < other.range.low;
    }
};

struct Export {
    RVA functionRva = 0;
    RVA symbolRva = 0;
    asp::BoxedString symbol;

    bool operator<(const Export& other) const {
        return functionRva < other.functionRva;
    }

    std::string_view getRawSymbol(Address base) const {
        if (symbolRva == 0) return "";
        return base.add(symbolRva).ptr<const char>();
    }

    std::string_view resolveSymbol(Demangler& demangler, Address base) {
        if (symbolRva == 0) return "";
        if (!symbol.empty()) {
            return symbol;
        }

        auto raw = base.add(symbolRva).ptr<const char>();
        this->symbol = demangler.demangleBoxed(raw);
        return symbol;
    }
};

struct Import {
    std::string_view dllName;
    asp::BoxedString symbol;
    RVA symbolRva;
    RVA iltRva;
    RVA iatRva;
    uint16_t ordinal = 0;
    bool importedByOrdinal = false;

    bool operator<(const Import& other) const {
        return iatRva < other.iatRva;
    }

    std::string_view getRawSymbol(Address base) const {
        if (symbolRva == 0) return "";
        return base.add(symbolRva).ptr<const char>();
    }

    std::string_view resolveSymbol(Demangler& demangler, Address base) {
        if (symbolRva == 0) return "";
        if (!symbol.empty()) {
            return symbol;
        }

        auto raw = base.add(symbolRva).ptr<const char>();
        this->symbol = demangler.demangleBoxed(raw);
        return symbol;
    }
};

struct PEModule::Impl {
    Address m_base;
    size_t m_size = 0;
    std::vector<Section> m_sections;
    std::unordered_map<RVA, Export*> m_cachedMidFuncRvas;
    Demangler m_demangler;
    bool m_initSuccessful = false;
    bool m_exportsInit = false;
    bool m_importsInit = false;
    bool m_hasReference = false;

    Impl(Address base) : m_base(base) {}

    ~Impl() {
        this->dropReference();
    }

    Address absolute(RVA rva) {
        return m_base.add(rva);
    }

    IMAGE_NT_HEADERS* ntHeader() {
        return m_base.add(m_base.ptr<IMAGE_DOS_HEADER>()->e_lfanew).ptr<IMAGE_NT_HEADERS>();
    }

    std::vector<Export>& exports() {
        this->parseExports();
        return m_exports;
    }

    std::vector<Import>& imports() {
        this->parseImports();
        return m_imports;
    }

    void initialize() {
        m_demangler.setOptions(DemanglerOptions {
            .isClass = false,
            .brief = true,
        });

        // get a strong reference to the module
        this->acquireReference();

        auto header = safeRead(m_base.ptr<IMAGE_DOS_HEADER>());
        if (!header) return;

        // if header is safe to read, assume the rest of the image probably is too
        if (header->e_magic != IMAGE_DOS_SIGNATURE) return;

        auto ntHeader = m_base.add(header->e_lfanew).ptr<IMAGE_NT_HEADERS>();
        m_size = ntHeader->OptionalHeader.SizeOfImage;

        this->parseSections(ntHeader);

        m_initSuccessful = true;
    }

    void parseSections(IMAGE_NT_HEADERS* ntHeader) {
        auto& fileHeader = ntHeader->FileHeader;

        for (size_t i = 0; i < fileHeader.NumberOfSections; i++) {
            auto section = IMAGE_FIRST_SECTION(ntHeader) + i;

            auto vsize = std::max(section->Misc.VirtualSize, section->SizeOfRawData);
            auto name = (const char*)section->Name;

            m_sections.push_back(Section {
                .header = section,
                .range = RVARange{section->VirtualAddress, section->VirtualAddress + vsize},
                .name = std::string{name, strnlen(name, sizeof(section->Name))},
                .executable = (section->Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0,
            });
        }

        std::ranges::sort(m_sections, std::less{});
    }

    void parseExports() {
        if (m_exportsInit) return;
        m_exportsInit = true;

        auto& exportDir = ntHeader()->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        if (exportDir.Size == 0) return;

        auto exports = m_base.add(exportDir.VirtualAddress).ptr<IMAGE_EXPORT_DIRECTORY>();
        auto functions = m_base.add(exports->AddressOfFunctions).ptr<DWORD>();
        auto names = m_base.add(exports->AddressOfNames).ptr<DWORD>();
        auto nameOrdinals = m_base.add(exports->AddressOfNameOrdinals).ptr<WORD>();

        for (size_t i = 0; i < exports->NumberOfFunctions; i++) {
            auto rva = functions[i];
            m_exports.push_back(Export {
                .functionRva = rva,
            });
        }

        for (size_t i = 0; i < exports->NumberOfNames; i++) {
            auto nameRva = names[i];
            auto eatIndex = nameOrdinals[i];

            // note that the function we want is not functions[i] but rather functions[eatIndex]
            auto& e = m_exports[eatIndex];
            e.symbolRva = nameRva;
        }

        // remove bad ones
        std::erase_if(m_exports, [&](Export& e) {
            auto rva = e.functionRva;
            for (auto& s : m_sections) {
                if (s.contains(rva)) {
                    return !s.executable; // not executable
                }
            }
            return true; // not executable
        });

        // sort exports
        std::ranges::sort(m_exports, std::less{});
    }

    void parseImports() {
        if (m_importsInit) return;
        m_importsInit = true;

        auto& importDir = ntHeader()->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (importDir.Size == 0) return;

        auto imp = m_base.add(importDir.VirtualAddress).ptr<IMAGE_IMPORT_DESCRIPTOR>();
        for (; imp->Name; imp++) {
            auto iltBase = imp->OriginalFirstThunk;
            if (!iltBase) continue;

            auto ilt = m_base.add(iltBase).ptr<IMAGE_THUNK_DATA>();
            auto dllName = m_base.add(imp->Name).ptr<const char>();

            for (size_t i = 0; ilt[i].u1.AddressOfData; i++) {
                Import import{};
                import.dllName = dllName;
                import.iltRva = RVA{iltBase + i * sizeof(IMAGE_THUNK_DATA)};
                import.iatRva = RVA{imp->FirstThunk + i * sizeof(IMAGE_THUNK_DATA)};

                auto u = ilt[i].u1;
                if (u.Ordinal & IMAGE_ORDINAL_FLAG) {
                    import.importedByOrdinal = true;
                    import.ordinal = uint16_t(u.Ordinal & 0xFFFF);
                } else {
                    // imported by name
                    auto* ibn = m_base.add(u.AddressOfData).ptr<IMAGE_IMPORT_BY_NAME>();
                    import.symbolRva = Address{&ibn->Name[0]}.sub(m_base);
                }

                m_imports.push_back(std::move(import));
            }
        }

        // sort
        std::ranges::sort(m_imports, std::less{});
    }

    void acquireReference() {
        if (m_hasReference) return;

        HMODULE h;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)m_base.value, &h)) {
            // failed
            return;
        }

        m_hasReference = true;
    }

    void dropReference() {
        if (!m_hasReference) return;

        FreeLibrary((HMODULE)m_base.value);
        m_hasReference = false;
    }

    // Binary search to find export starting at exact RVA
    Export* findFunctionByRva(RVA rva) {
        auto it = std::ranges::lower_bound(this->exports(), rva, std::less{}, &Export::functionRva);
        if (it == m_exports.end() || it->functionRva != rva) {
            return nullptr;
        }
        return &*it;
    }

    // Same thing but the address may not be the start of the function and instead be inside
    // Less precise
    Export* findFunctionByRvaInside(RVA rva);

    Section* findSectionByRva(RVA rva) {
        // find the first section with lower or equal base
        auto it = std::ranges::upper_bound(m_sections, rva, std::less{}, [](const Section& s) {
            return s.range.low;
        });

        if (it == m_sections.begin()) {
            return nullptr;
        }

        --it;
        if (it->contains(rva)) {
            return &*it;
        }

        return nullptr;
    }

    Import* findImportByIatRva(RVA rva) {
        auto it = std::ranges::lower_bound(this->imports(), rva, std::less{}, &Import::iatRva);
        if (it == m_imports.end() || it->iatRva != rva) {
            return nullptr;
        }
        return &*it;
    }

    std::optional<PEExport> convertExport(Export* exp, const GetExportOptions& options) {
        if (!exp) return std::nullopt;

        PEExport result {
            .functionRva = exp->functionRva,
            .symbolRva = exp->symbolRva,
            .rawSymbol = exp->getRawSymbol(m_base),
        };

        if (options.resolve) {
            result.symbol = exp->resolveSymbol(m_demangler, m_base);
        }

        return result;
    }

    std::optional<PEImport> convertImport(Import* imp, const GetImportOptions& options) {
        if (!imp) return std::nullopt;

        PEImport result {
            .dllName = imp->dllName,
            .rawSymbol = imp->getRawSymbol(m_base),
            .symbolRva = imp->symbolRva,
            .iltRva = imp->iltRva,
            .iatRva = imp->iatRva,
            .ordinal = imp->ordinal,
            .importedByOrdinal = imp->importedByOrdinal,
        };

        if (options.resolve) {
            result.symbol = imp->resolveSymbol(m_demangler, m_base);
        }

        return result;
    }

    std::optional<PESection> convertSection(Section* section) {
        if (!section) return std::nullopt;

        return PESection {
            .range = section->range,
            .name = section->name,
            .executable = section->executable,
        };
    }

private:
    std::vector<Export> m_exports;
    std::vector<Import> m_imports; // sorted by IAT RVA
};

// boy here we go

#ifdef CRASHY_DISASM
static size_t tryFindFunctionBounds(Address start, size_t limit) {
    Address end = start.add(limit);
    Address pos = start;

    DisassemblerImpl disassembler;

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

Export* PEModule::Impl::findFunctionByRvaInside(RVA rva) {
    this->parseExports();
    auto cacheIt = m_cachedMidFuncRvas.find(rva);
    if (cacheIt != m_cachedMidFuncRvas.end()) {
        // already looked this one up before, return cached result
        return cacheIt->second;
    }

    auto bail = [&]() {
        m_cachedMidFuncRvas.emplace(rva, nullptr);
        return nullptr;
    };

    // find the first function with lower or equal rva
    auto it = std::ranges::upper_bound(m_exports, rva, std::less{}, &Export::functionRva);
    if (it == m_exports.begin()) {
        return bail();
    }

    auto nextIt = it;
    auto& candidate = *(--it);
    size_t distanceFromCandidate = rva - candidate.functionRva;

    if (distanceFromCandidate == 0) {
        // exact match
        m_cachedMidFuncRvas.emplace(rva, &candidate);
        return &candidate;
    }

#ifdef CRASHY_DISASM
    auto section = this->findSectionByRva(candidate.functionRva);
    auto searchedSection = this->findSectionByRva(rva);
    if (!section || !searchedSection || *section != *searchedSection) {
        // not in the same section or either of them is not a valid executable section, nothing to do
        return bail();
    }

    // find the next symbol that goes after this one
    std::optional<size_t> limit;
    if (nextIt != m_exports.end()) {
        // if there's a next symbol, limit scan to the start of that symbol
        auto& nextExport = *nextIt;
        limit = nextExport.functionRva - candidate.functionRva;
    }

    if (!limit) {
        // no limit - scan until section end
        limit = std::min<size_t>(section->range.high - candidate.functionRva, 0x4000);
    }

    size_t lim = limit.value_or(0x1000);
    // don't scan too much after the rva
    lim = std::min<size_t>(lim, distanceFromCandidate + 32);

    auto candidateSize = tryFindFunctionBounds(this->absolute(candidate.functionRva), lim);
    if (candidateSize == 0) {
        return bail();
    }

    if (distanceFromCandidate >= candidateSize) {
        return bail();
    }

    // otherwise it's likely a good candidate
    m_cachedMidFuncRvas.emplace(rva, &candidate);
    return &candidate;
#else
    m_cachedMidFuncRvas.emplace(rva, nullptr);
    return nullptr;
#endif
}

PEModule::PEModule(Address base) : m_impl(std::make_shared<Impl>(base)) {
    m_impl->initialize();
}

Address PEModule::base() const {
    return m_impl->m_base;
}

size_t PEModule::size() const {
    return m_impl->m_size;
}

bool PEModule::valid() const {
    return m_impl->m_initSuccessful;
}

size_t PEModule::getExportCount() const {
    return m_impl->exports().size();
}

std::optional<PEExport> PEModule::getExportByIndex(size_t index, const GetExportOptions& options) {
    m_impl->parseExports();
    if (index >= m_impl->exports().size()) return std::nullopt;
    return m_impl->convertExport(&m_impl->exports()[index], options);
}

std::optional<PEExport> PEModule::getExportByRva(RVA rva, const GetExportOptions& options) {
    auto* e = m_impl->findFunctionByRva(rva);
    return m_impl->convertExport(e, options);
}

std::optional<PEExport> PEModule::getExportByRvaInside(RVA rva, const GetExportOptions& options) {
    auto* e = m_impl->findFunctionByRvaInside(rva);
    return m_impl->convertExport(e, options);
}

size_t PEModule::getImportCount() const {
    return m_impl->imports().size();
}

std::optional<PEImport> PEModule::getImportByIndex(size_t index, const GetImportOptions& options) {
    if (index >= m_impl->imports().size()) return std::nullopt;
    return m_impl->convertImport(&m_impl->imports()[index], options);
}

std::optional<PEImport> PEModule::getImportByIatRva(RVA rva, const GetImportOptions& options) {
    auto* e = m_impl->findImportByIatRva(rva);
    return m_impl->convertImport(e, options);
}

size_t PEModule::getSectionCount() const {
    return m_impl->m_sections.size();
}

std::optional<PESection> PEModule::getSectionByIndex(size_t index) {
    if (index >= m_impl->m_sections.size()) return std::nullopt;
    return m_impl->convertSection(&m_impl->m_sections[index]);
}

std::optional<PESection> PEModule::getSectionByRva(RVA rva) {
    auto* s = m_impl->findSectionByRva(rva);
    return m_impl->convertSection(s);
}

static std::optional<PEModule> getValidModule(Address base) {
    auto module = g_cache.get(base);
    if (!module.valid()) return std::nullopt;
    return module;
}

std::optional<PEModule> getPEModule(Address base) {
    return getValidModule(base);
}

std::optional<PEModule> getPEModuleContaining(Address base) {
    PVOID dummy;
    auto pc = RtlPcToFileHeader(base.ptr(), &dummy);
    if (!pc) return std::nullopt;

    return getValidModule(Address{pc});
}

std::optional<PEModule> getPEModuleByName(const char* name) {
    HMODULE h = GetModuleHandleA(name);
    return h ? getValidModule(Address{h}) : std::nullopt;
}

std::optional<PEModule> getPEModuleByName(const wchar_t* name) {
    HMODULE h = GetModuleHandleW(name);
    return h ? getValidModule(Address{h}) : std::nullopt;
}

}
