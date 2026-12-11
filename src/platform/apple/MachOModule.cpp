#include <crashy/module/MachOModule.hpp>
#include <crashy/util/Memory.hpp>
#include <asp/ptr/BoxedString.hpp>
#include <util/ModuleCache.hpp>
#include <asp/iter.hpp>

#include <mach-o/loader.h>
#include <dlfcn.h>

namespace crashy {

static ModuleCache<MachOModule> g_cache;

static uint64_t decodeULEB128(const uint8_t*& p) {
    uint64_t result = 0;
    uint64_t shift = 0;
    do {
        result |= (uint64_t(*p & 0x7f) << shift);
        shift += 7;
    } while (*p++ & 0x80);
    return result;
}

struct Section {
    RVARange range;
    std::string name;
    uint32_t flags;

    bool contains(RVA rva) const {
        return range.contains(rva);
    }

    bool operator==(const Section& other) const {
        return range == other.range;
    }

    bool operator<(const Section& other) const {
        return range.low < other.range.low;
    }
};

struct Segment {
    RVARange range;
    uint64_t fileOffset;
    std::string name;
    std::vector<Section> sections;

    bool operator<(const Segment& other) const {
        return range.low < other.range.low;
    }
};

struct MachOModule::Impl {
    Address m_base;
    size_t m_size = 0;
    Address m_textVMAddr;
    const linkedit_data_command* m_ldc = nullptr;
    std::vector<Segment> segments;
    std::vector<RVA> functionStarts;
    bool m_initSuccessful;

    Address absolute(RVA rva) {
        return m_base.add(rva);
    }

    void initialize() {
        auto header = m_base.ptr<const mach_header_64>();
        this->parseCommands(header);
    }

    void parseCommands(const mach_header_64* header) {
        auto cmd = reinterpret_cast<const load_command*>(header + 1);
        for (uint32_t i = 0; i < header->ncmds; i++) {
            if (cmd->cmd == LC_SEGMENT_64) {
                Segment segment{};

                auto seg = reinterpret_cast<const segment_command_64*>(cmd);
                segment.range = RVARange(seg->vmaddr, seg->vmaddr + seg->vmsize);
                segment.name = std::string{seg->segname, strnlen(seg->segname, sizeof(seg->segname))};
                segment.fileOffset = seg->fileoff;

                if (segment.name == SEG_TEXT) {
                    m_textVMAddr = seg->vmaddr;
                }

                auto sects = reinterpret_cast<const section_64*>(seg + 1);
                for (uint32_t j = 0; j < seg->nsects; j++) {
                    auto& sect = sects[j];
                    segment.sections.push_back(Section {
                        .range = RVARange(sect.addr, sect.addr + sect.size),
                        .name = std::string{sect.sectname, strnlen(sect.sectname, sizeof(sect.sectname))},
                        .flags = sect.flags,
                    });
                }

                std::ranges::sort(segment.sections, std::less{});
                segments.push_back(std::move(segment));
            } else if (cmd->cmd == LC_FUNCTION_STARTS) {
                m_ldc = reinterpret_cast<const linkedit_data_command*>(cmd);
            }

            cmd = reinterpret_cast<const struct load_command*>((const char*)cmd + cmd->cmdsize);
        }

        std::ranges::sort(segments, std::less{});
    }

    void parseFunctionStarts() {
        if (!this->functionStarts.empty()) return;

        auto seg = this->findSegmentByName(SEG_LINKEDIT);
        if (!seg || !m_ldc) return;

        auto header = m_base.ptr<const mach_header_64>();

        uintptr_t slide = reinterpret_cast<uintptr_t>(header) - m_textVMAddr;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(seg->range.low + slide + (m_ldc->dataoff - seg->fileOffset));
        const uint8_t* end = p + m_ldc->datasize;

        uintptr_t currentOffset = 0;
        while (p < end && *p) {
            uint64_t delta = decodeULEB128(p);
            if (delta == 0) break;
            currentOffset += delta;
            functionStarts.push_back(currentOffset);
        }
    }

    Segment* findSegmentByName(std::string_view name) {
        return asp::iter::from(segments)
            .map([](Segment& seg) { return &seg; })
            .find([name](Segment* seg) { return seg->name == name; })
            .value_or(nullptr);
    }

    Segment* findSegmentByRVA(RVA rva) {
        auto it = std::ranges::upper_bound(segments, rva, std::less{}, [](const Segment& seg) {
            return seg.range.low;
        });

        if (it == segments.begin()) {
            return nullptr;
        }

        --it;
        if (it->range.contains(rva)) {
            return &*it;
        }

        return nullptr;
    }

    Section* findSectionByRVA(RVA rva) {
        // first find segment
        auto* seg = this->findSegmentByRVA(rva);
        if (!seg) return nullptr;

        // then section
        auto it = std::ranges::upper_bound(seg->sections, rva, std::less{}, [](const Section& sect) {
            return sect.range.low;
        });

        if (it == seg->sections.begin()) {
            return nullptr;
        }

        --it;
        if (it->range.contains(rva)) {
            return &*it;
        }

        return nullptr;
    }

    Section* findSectionByName(std::string_view name) {
        return asp::iter::from(segments)
            .flatMap([](Segment& seg) { return asp::iter::from(seg.sections); })
            .map([](Section& sect) { return &sect; })
            .find([name](Section* sect) { return sect->name == name; })
            .value_or(nullptr);
    }

    std::optional<MachOSegment> convertSegment(Segment* segment) {
        if (!segment) return std::nullopt;

        return MachOSegment {
            .range = segment->range,
            .name = segment->name,
            .fileOffset = segment->fileOffset,
            .sections = segment->sections.size(),
        };
    }

    std::optional<MachOSection> convertSection(Section* section) {
        if (!section) return std::nullopt;

        return MachOSection {
            .range = section->range,
            .name = section->name,
            .flags = section->flags,
        };
    }
};

MachOModule::MachOModule(Address base) : m_impl(std::make_shared<Impl>(base)) {
    m_impl->initialize();
}

Address MachOModule::base() const {
    return m_impl->m_base;
}

size_t MachOModule::size() const {
    return m_impl->m_size;
}

bool MachOModule::valid() const {
    return m_impl->m_initSuccessful;
}

size_t MachOModule::getSegmentCount() const {
    return m_impl->segments.size();
}

std::optional<MachOSegment> MachOModule::getSegmentByIndex(size_t index) {
    if (index >= m_impl->segments.size()) return std::nullopt;
    return m_impl->convertSegment(&m_impl->segments[index]);
}

std::optional<MachOSegment> MachOModule::getSegmentByRVA(RVA rva) {
    auto* s = m_impl->findSegmentByRVA(rva);
    return m_impl->convertSegment(s);
}

std::optional<MachOSegment> MachOModule::getSegmentByName(std::string_view name) {
    auto* s = m_impl->findSegmentByName(name);
    return m_impl->convertSegment(s);
}

std::optional<MachOSection> MachOModule::getSectionByIndex(MachOSegment& segment, size_t index) {
    auto* s = m_impl->findSegmentByRVA(segment.range.low);
    if (!s || index >= s->sections.size()) return std::nullopt;

    return m_impl->convertSection(&s->sections[index]);
}

std::optional<MachOSection> MachOModule::getSectionByRVA(RVA rva) {
    auto* s = m_impl->findSectionByRVA(rva);
    return m_impl->convertSection(s);
}

std::optional<MachOSection> MachOModule::getSectionByName(std::string_view name) {
    auto* s = m_impl->findSectionByName(name);
    return m_impl->convertSection(s);
}

std::span<const RVA> MachOModule::getFunctionStarts() const {
    m_impl->parseFunctionStarts();
    return m_impl->functionStarts;
}

std::optional<MachOModule> getMachOModule(Address base) {
    return g_cache.get(base);
}

std::optional<MachOModule> getMachOModuleContaining(Address addr) {
    Dl_info info{};
    if (!dladdr(addr.ptr(), &info) || !info.dli_fbase) {
        return {};
    }

    Address base{info.dli_fbase};
    return getMachOModule(base);
}

}
