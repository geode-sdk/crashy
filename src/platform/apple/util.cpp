#include <crashy/util/Memory.hpp>
#include <mach/mach.h>
#include <mach/mach_vm.h>

namespace crashy {

bool safeRead(Address address, void* buf, size_t bufSize) noexcept {
    mach_vm_size_t out = 0;
    auto kr = mach_vm_read_overwrite(
        mach_task_self(),
        (mach_vm_address_t)address.ptr(),
        bufSize,
        (mach_vm_address_t)buf,
        &out
    );

    return kr == KERN_SUCCESS && out == bufSize;
}

}
