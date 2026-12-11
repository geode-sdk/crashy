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

    // if this isn't the same section, then it's not a valid function start
    auto targetSection = module->getSectionByRVA(relativeAddress);
    auto startSection = module->getSectionByRVA(funcStart);
    if (!targetSection || !startSection || *targetSection != *startSection) {
        return std::nullopt;
    }

    return module->base().add(funcStart);
}

}
