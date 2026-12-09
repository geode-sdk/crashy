#pragma once
#include <crashy/builtin/windows/WindowsSymbolizerHelper.hpp>
#include <crashy/util/Memory.hpp>
#include <crashy/util/Demangle.hpp>
#include <asp/ptr/BoxedString.hpp>

#ifdef CRASHY_DISASM
# include <builtin/DisasmImplX64.hpp>
#endif

namespace crashy {

struct Export {
    RVA m_functionRva = 0;
    RVA m_symbolRva = 0;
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
    std::unordered_map<RVA, Export*> m_cachedMidFuncRvas;
    std::vector<RVARange> m_executableSections;
    Address m_base;

    bool empty() const {
        return m_exports.empty();
    }

    void initialize(Address base);
    // Binary search to find export at exact rva (not absolute address!!!)
    Export* findFunctionByRva(RVA rva);
    // Same thing but the address may not be the start of the function and instead be inside
    // Less precise
    Export* findFunctionByRvaInside(RVA rva);

    std::optional<RVARange> findSectionByRva(RVA rva);
};

struct ModuleSymbolCache {
    std::unordered_map<Address, CachedModuleExports> m_modules;
    Demangler m_demangler;

    CachedModuleExports& getModule(Address base);
};

std::shared_ptr<ModuleSymbolCache> sharedSymbolCache();

}
