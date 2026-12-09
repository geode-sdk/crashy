#include <crashy/util/Memory.hpp>
#include "AppleBackend.hpp"
#include <mach/mach.h>
#include <mach/vm_map.h>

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
    auto backend = AppleBackend::get();
    if (!backend) return std::nullopt;

    Address imageBase;
    if (!hintImage) {
        imageBase = backend->findImageBaseForAddress(instruction);
    } else {
        imageBase = hintImage->base;
    }

    if (!imageBase || imageBase > instruction) return std::nullopt;

    RVA relativeAddress = instruction - imageBase;

    auto& module = backend->getMachModule(imageBase);

    // if this isn't a part of real executable code, ignore it
    auto startRva = module.findStart(relativeAddress);

    return startRva.transform([&](RVA rva) {
        return imageBase.add(rva);
    });
}

}
