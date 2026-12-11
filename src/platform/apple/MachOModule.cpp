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
    uint64_t fileSize;
    std::string name;
    std::vector<Section> sections;

    bool operator<(const Segment& other) const {
        return range.low < other.range.low;
    }
};

struct MachOModule::Impl {
    Address m_base;
    size_t m_size = 0;
    Address m_textVMBase;
    const linkedit_data_command* m_ldc = nullptr;
    std::vector<Segment> segments;
    std::vector<RVA> functionStarts;
    bool m_initSuccessful = false;
    void* m_reference = nullptr;

    ~Impl() {
        this->dropReference();
    }

    Address absolute(RVA rva) {
        return m_base.add(rva);
    }

    void initialize() {
        auto header = m_base.ptr<const mach_header_64>();
        auto headerCopy = safeRead(header);
        if (!headerCopy || headerCopy->magic != MH_MAGIC_64) return;

        // get a strong reference to the module
        this->acquireReference();

        if (!this->parseTextAddr(header)) return;

        this->parseCommands(header);
        if (segments.empty()) return;

        // initialize size
        auto& lastSeg = segments.back();
        m_size = lastSeg.range.high;

        m_initSuccessful = true;
    }

    void parseCommands(const mach_header_64* header) {
        auto cmd = reinterpret_cast<const load_command*>(header + 1);
        for (uint32_t i = 0; i < header->ncmds; i++) {
            auto next = reinterpret_cast<const struct load_command*>((const char*)cmd + cmd->cmdsize);

            if (cmd->cmd == LC_SEGMENT_64) {
                auto seg = reinterpret_cast<const segment_command_64*>(cmd);
                auto segName = std::string_view{seg->segname, strnlen(seg->segname, sizeof(seg->segname))};
                RVA segStart = Address{seg->vmaddr}.sub(m_textVMBase);
                if (segName == SEG_PAGEZERO) {
                    cmd = next;
                    continue;
                }

                Segment segment{};
                segment.range = RVARange(segStart, segStart + seg->vmsize);
                segment.name = segName;
                segment.fileOffset = seg->fileoff;
                segment.fileSize = seg->filesize;

                auto sects = reinterpret_cast<const section_64*>(seg + 1);
                for (uint32_t j = 0; j < seg->nsects; j++) {
                    auto& sect = sects[j];
                    RVA sectStart = Address{sect.addr}.sub(m_textVMBase);

                    segment.sections.push_back(Section {
                        .range = RVARange(sectStart, sectStart + sect.size),
                        .name = std::string{sect.sectname, strnlen(sect.sectname, sizeof(sect.sectname))},
                        .flags = sect.flags,
                    });
                }

                std::ranges::sort(segment.sections, std::less{});
                segments.push_back(std::move(segment));
            } else if (cmd->cmd == LC_FUNCTION_STARTS) {
                m_ldc = reinterpret_cast<const linkedit_data_command*>(cmd);
            }

            cmd = next;
        }

        std::ranges::sort(segments, std::less{});
    }

    bool parseTextAddr(const mach_header_64* header) {
        auto cmd = reinterpret_cast<const load_command*>(header + 1);
        for (uint32_t i = 0; i < header->ncmds; i++) {
            if (cmd->cmd == LC_SEGMENT_64) {
                auto seg = reinterpret_cast<const segment_command_64*>(cmd);
                auto name = std::string_view{seg->segname, strnlen(seg->segname, sizeof(seg->segname))};

                if (name == SEG_TEXT) {
                    m_textVMBase = seg->vmaddr;
                    return true;
                }
            }

            cmd = reinterpret_cast<const struct load_command*>((const char*)cmd + cmd->cmdsize);
        }

        return false;
    }

    void parseFunctionStarts() {
        if (!this->functionStarts.empty()) return;

        auto seg = this->findSegmentByName(SEG_LINKEDIT);
        if (!seg || !m_ldc) return;

        uint64_t rel = m_ldc->dataoff - seg->fileOffset;

        auto* p = m_base.add(seg->range.low + rel).ptr<const uint8_t>();
        auto* end = p + m_ldc->datasize;

        uintptr_t currentOffset = 0;
        while (p < end && *p) {
            uint64_t delta = decodeULEB128(p);
            if (delta == 0) break;
            currentOffset += delta;
            functionStarts.push_back(currentOffset);
        }
    }

    void acquireReference() {
        if (m_reference) return;

        Dl_info info{};
        if (!dladdr(m_base.ptr(), &info) || !info.dli_fbase) {
            return;
        }

        m_reference = dlopen(info.dli_fname, RTLD_NOLOAD | RTLD_LAZY | RTLD_LOCAL);
    }

    void dropReference() {
        if (!m_reference) return;

        dlclose(m_reference);
        m_reference = nullptr;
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

    Section* findSectionByName(std::string_view segmentName, std::string_view sectionName) {
        return asp::iter::from(segments)
            .filter([&](Segment& seg) { return seg.name == segmentName; })
            .flatMap([](Segment& seg) { return asp::iter::from(seg.sections); })
            .map([](Section& sect) { return &sect; })
            .find([&](Section* sect) { return sect->name == sectionName; })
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

std::optional<MachOSection> MachOModule::getSectionByIndex(const MachOSegment& segment, size_t index) {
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

std::optional<MachOSection> MachOModule::getSectionByName(std::string_view segmentName, std::string_view sectionName) {
    auto* s = m_impl->findSectionByName(segmentName, sectionName);
    return m_impl->convertSection(s);
}

std::span<const RVA> MachOModule::getFunctionStarts() const {
    m_impl->parseFunctionStarts();
    return m_impl->functionStarts;
}

static std::optional<MachOModule> getValidModule(Address base) {
    auto module = g_cache.get(base);
    if (!module.valid()) return std::nullopt;
    return module;
}

std::optional<MachOModule> getMachOModule(Address base) {
    return getValidModule(base);
}

std::optional<MachOModule> getMachOModuleContaining(Address addr) {
    Dl_info info{};
    if (!dladdr(addr.ptr(), &info) || !info.dli_fbase) {
        return {};
    }

    Address base{info.dli_fbase};
    return getValidModule(base);
}

}
