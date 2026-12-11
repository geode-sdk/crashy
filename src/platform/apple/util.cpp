#include <crashy/util/Memory.hpp>
#include <crashy/Types.hpp>
#include <crashy/module/MachOModule.hpp>
#include <mach/mach.h>
#include <mach/vm_map.h>
#include <mach-o/loader.h>

namespace crashy {

bool safeRead(Address address, void* buf, size_t bufSize) noexcept {
    vm_size_t out = 0;
    auto kr = vm_read_overwrite(
        mach_task_self(),
        (vm_address_t)address.ptr(),
        bufSize,
        (vm_address_t)buf,
        &out
    );

    return kr == KERN_SUCCESS && out == bufSize;
}

static bool isCodeSection(const MachOSection& section) {
    if ((section.flags & SECTION_TYPE) != S_REGULAR) {
        // __stubs
        return false;
    }

    if (!(section.flags & (S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS))) {
        // __const, __unwind_info, etc.
        return false;
    }

    if (section.flags & S_ATTR_DEBUG) {
        // debug data
        return false;
    }

    return true;
}

std::optional<Address> findFunctionStart(Address instruction, const Image* hintImage) {
    std::optional<MachOModule> module;

    if (hintImage) {
        module = getMachOModule(hintImage->base);
    } else {
        module = getMachOModuleContaining(instruction);
    }

    if (!module || !module->contains(instruction)) return std::nullopt;

    RVA relativeAddress = instruction - module->base();

    auto functionStarts = module->getFunctionStarts();
    if (functionStarts.empty()) return std::nullopt;

    auto it = std::ranges::upper_bound(functionStarts, relativeAddress);
    if (it == functionStarts.begin()) return std::nullopt;

    RVA funcStart = *(--it);

    // if this isn't a part of real executable code, ignore it
    auto section = module->getSectionByRVA(funcStart);
    if (!section || !isCodeSection(*section)) return std::nullopt;

    return module->base().add(funcStart);
}

}
