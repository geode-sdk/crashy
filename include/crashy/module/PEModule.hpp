#pragma once
#include <crashy/util/Address.hpp>
#include <crashy/util/Platform.hpp>
#include <asp/iter.hpp>
#include <memory>

namespace crashy {

struct PEModule;

/// Represents a single section in a PE module
struct PESection {
    RVARange range;
    /// Name of the section
    std::string_view name;
    /// Whether the data in the section can be executed
    bool executable = false;

    /// Returns the absolute address where this section begins. For RVA use `range.low`.
    Address start(PEModule& module) const;
    /// Returns the absolute address where this section ends. For RVA use `range.high`.
    Address end(PEModule& module) const;

    size_t size() const {
        return range.high - range.low;
    }
};

struct PEExport {
    /// Relative offset to function start from the base
    RVA functionRva;
    /// Relative offset to the raw symbol string from the base, or 0 if not available
    RVA symbolRva;
    /// Pointer to the raw symbol string, if available
    std::string_view rawSymbol;
    /// Resolved & demangled symbol, if available and resolution is enabled
    std::string_view symbol;
};

struct PEImport {
    /// The name of the DLL that this symbol is imported from. Cannot be empty.
    std::string_view dllName;
    /// Resolved & demangled symbol, if not imported by ordinal and resolution is enabled.
    std::string_view symbol;
    /// Raw symbol string, if not imported by ordinal.
    std::string_view rawSymbol;
    /// RVA of the raw symbol string in the DLL, or 0 if not available
    RVA symbolRva;
    /// RVA of this slot in the ILT
    RVA iltRva;
    /// RVA of this slot in the IAT
    RVA iatRva;
    /// The ordinal of the imported function, if imported by ordinal. 0 if not available.
    uint16_t ordinal = 0;
    /// Whether this symbol is imported by ordinal. If `true` then ordinal must be nonzero.
    /// If `false`, then `rawSymbol` must be non-empty.
    bool importedByOrdinal = false;
};

struct GetExportOptions {
    /// Whether to resolve and demangle the symbol string
    bool resolve = true;
};

struct GetImportOptions {
    /// Whether to resolve and demangle the symbol string
    bool resolve = true;
};

struct PESectionIterator : asp::iter::Iter<PESectionIterator, PESection> {
    PESectionIterator(PEModule& module) : m_module(module) {}
    std::optional<PESection> next();
private:
    PEModule& m_module;
    size_t m_idx = 0;
};

struct PEExportIterator : asp::iter::Iter<PEExportIterator, PEExport> {
    PEExportIterator(PEModule& module) : m_module(module) {}
    std::optional<PEExport> next();
private:
    PEModule& m_module;
    size_t m_idx = 0;
};

struct PEImportIterator : asp::iter::Iter<PEImportIterator, PEImport> {
    PEImportIterator(PEModule& module) : m_module(module) {}
    std::optional<PEImport> next();
private:
    PEModule& m_module;
    size_t m_idx = 0;
};

/// A shared handle to a PE module, this can be cheaply copied while referring to the same module.
/// Note that this is not thread-safe, and potentially mutating operations must be used by one thread at a time.
struct CRASHY_DLL PEModule {
    PEModule(Address base);
    PEModule(const PEModule&) = default;
    PEModule& operator=(const PEModule&) = default;
    PEModule(PEModule&&) = default;
    PEModule& operator=(PEModule&&) = default;

    Address base() const;
    size_t size() const;
    bool valid() const;

    size_t getSectionCount() const;
    /// Gets the section by its index. Sections are sorted by address ascending.
    std::optional<PESection> getSectionByIndex(size_t index);
    /// Gets the section that contains the given RVA.
    std::optional<PESection> getSectionByRva(RVA rva);
    /// Gets the section that contains the given absolute runtime address.
    std::optional<PESection> getSectionByAddress(Address address) {
        auto rva = address.sub(this->base());
        return this->getSectionByRva(rva);
    }
    /// Returns an iterator over all sections in this module. Sections are sorted by address ascending.
    PESectionIterator sections() {
        return PESectionIterator(*this);
    }

    size_t getExportCount() const;
    /// Gets the export by its index. Exports are sorted by address ascending.
    std::optional<PEExport> getExportByIndex(size_t index, const GetExportOptions& options = {});
    /// Gets the export by exact RVA of the function start
    std::optional<PEExport> getExportByRva(RVA rva, const GetExportOptions& options = {});
    /// Gets the export by an RVA that may be somewhere inside the function. This is far less precise and may return false positives.
    std::optional<PEExport> getExportByRvaInside(RVA rva, const GetExportOptions& options = {});
    /// Returns an iterator over all exports in this module. Exports are sorted by address ascending.
    PEExportIterator exports() {
        return PEExportIterator(*this);
    }

    size_t getImportCount() const;
    /// Gets the import by its index. Imports are sorted by IAT RVA ascending.
    std::optional<PEImport> getImportByIndex(size_t index, const GetImportOptions& options = {});
    /// Gets an import by the IAT RVA.
    std::optional<PEImport> getImportByIatRva(RVA rva, const GetImportOptions& options = {});
    /// Returns an iterator over all imports in this module. Imports are sorted by IAT RVA ascending.
    PEImportIterator imports() {
        return PEImportIterator(*this);
    }

private:
    struct Impl;
    std::shared_ptr<Impl> m_impl;
};

/// Returns a parsed PE module that is currently mapped to this base address.
/// If `base` does not represent a valid base address, returns nullopt.
///
/// This utilizes internal cache, and is not thread-safe. Calling this function multiple times
/// will return a handle to the same module, so work is not done redundantly.
CRASHY_DLL std::optional<PEModule> getPEModule(Address base);

/// Returns a parsed PE module that contains this address. If no module is found for this address, returns nullopt.
/// Utilizes cache, same as `getPEModule`.
CRASHY_DLL std::optional<PEModule> getPEModuleContaining(Address addr);

/// Returns a parsed PE module by the given name. If no module is currently mapped with this name, returns nullopt.
/// Utilizes cache, same as `getPEModule`.
CRASHY_DLL std::optional<PEModule> getPEModuleByName(const char* name);

/// Returns a parsed PE module by the given name. If no module is currently mapped with this name, returns nullopt.
/// Utilizes cache, same as `getPEModule`.
CRASHY_DLL std::optional<PEModule> getPEModuleByName(const wchar_t* name);

inline Address PESection::start(PEModule& module) const {
    return module.base().add(range.low);
}

inline Address PESection::end(PEModule& module) const {
    return module.base().add(range.high);
}

inline std::optional<PESection> PESectionIterator::next() {
    if (m_idx >= m_module.getSectionCount()) {
        return std::nullopt;
    }

    return m_module.getSectionByIndex(m_idx++);
}

inline std::optional<PEExport> PEExportIterator::next() {
    if (m_idx >= m_module.getExportCount()) {
        return std::nullopt;
    }

    return m_module.getExportByIndex(m_idx++);
}

inline std::optional<PEImport> PEImportIterator::next() {
    if (m_idx >= m_module.getImportCount()) {
        return std::nullopt;
    }

    return m_module.getImportByIndex(m_idx++);
}

}
