#pragma once
#include <crashy/util/Address.hpp>
#include <crashy/util/Platform.hpp>
#include <asp/iter.hpp>
#include <memory>

namespace crashy {

struct MachOModule;

/// Represents a single section in a MachO module
struct MachOSection {
    RVARange range;
    /// Name of the section
    std::string_view name;
    uint32_t flags;

    /// Returns the absolute address where this section begins. For RVA use `range.low`.
    Address start(MachOModule& module) const;
    /// Returns the absolute address where this section ends. For RVA use `range.high`.
    Address end(MachOModule& module) const;

    size_t size() const {
        return range.high - range.low;
    }

    bool contains(RVA rva) const {
        return range.contains(rva);
    }

    bool operator==(const MachOSection& other) const {
        return range == other.range;
    }
};

/// Represents a single segment in a MachO module, which may contain multiple sections.
struct MachOSegment {
    RVARange range;
    /// Name of the segment
    std::string_view name;
    uint64_t fileOffset;
    /// How many sections are in this segment
    size_t sections;

    /// Returns the absolute address where this section begins. For RVA use `range.low`.
    Address start(MachOModule& module) const;
    /// Returns the absolute address where this section ends. For RVA use `range.high`.
    Address end(MachOModule& module) const;

    size_t size() const {
        return range.high - range.low;
    }

    bool contains(RVA rva) const {
        return range.contains(rva);
    }

    bool operator==(const MachOSegment& other) const {
        return range == other.range;
    }
};

/// A shared handle to a MachO module, this can be cheaply copied while referring to the same module.
/// Note that this is not thread-safe, and potentially mutating operations must be used by one thread at a time.
struct CRASHY_DLL MachOModule {
    MachOModule(Address base);
    MachOModule(const MachOModule&) = default;
    MachOModule& operator=(const MachOModule&) = default;
    MachOModule(MachOModule&&) = default;
    MachOModule& operator=(MachOModule&&) = default;

    Address base() const;
    size_t size() const;
    bool valid() const;

    AddressRange range() const {
        return AddressRange(base(), base().add(size()));
    }

    bool contains(Address addr) const {
        return range().contains(addr);
    }

    size_t getSegmentCount() const;
    /// Gets the segment at the given index. Segments are sorted by their address ascending.
    std::optional<MachOSegment> getSegmentByIndex(size_t index);
    /// Gets the segment that contains the given RVA. Returns nullopt if no segment contains this RVA.
    std::optional<MachOSegment> getSegmentByRVA(RVA rva);
    /// Gets the segment with the given name. Returns nullopt if no segment has this name.
    std::optional<MachOSegment> getSegmentByName(std::string_view name);

    /// Get the section inside the given segment at the given index. Sections are sorted by their address ascending.
    std::optional<MachOSection> getSectionByIndex(const MachOSegment& segment, size_t index);
    /// Gets the section that contains the given RVA. Returns nullopt if no section contains this RVA.
    std::optional<MachOSection> getSectionByRVA(RVA rva);
    /// Gets the section with the given name. Returns nullopt if no section has this name.
    std::optional<MachOSection> getSectionByName(std::string_view name);
    /// Gets the segment with the given name, and then a section with the given name. Returns nullopt if failed to find.
    std::optional<MachOSection> getSectionByName(std::string_view segmentName, std::string_view sectionName);

    /// Returns a list of starts of functions in the binary, relative to the image base.
    std::span<const RVA> getFunctionStarts() const;

private:
    struct Impl;
    std::shared_ptr<Impl> m_impl;
};

/// Returns a parsed MachO module that is currently mapped to this base address.
/// If `base` does not represent a valid base address, returns nullopt.
///
/// This utilizes internal cache, and is not thread-safe. Calling this function multiple times
/// will return a handle to the same module, so work is not done redundantly.
CRASHY_DLL std::optional<MachOModule> getMachOModule(Address base);

/// Returns a parsed MachO module that contains this address. If no module is found for this address, returns nullopt.
/// Utilizes cache, same as `getMachOModule`.
CRASHY_DLL std::optional<MachOModule> getMachOModuleContaining(Address addr);

inline Address MachOSection::start(MachOModule& module) const {
    return module.base().add(range.low);
}

inline Address MachOSection::end(MachOModule& module) const {
    return module.base().add(range.high);
}

inline Address MachOSegment::start(MachOModule& module) const {
    return module.base().add(range.low);
}

inline Address MachOSegment::end(MachOModule& module) const {
    return module.base().add(range.high);
}

}
