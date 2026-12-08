#include <crashy/util/Memory.hpp>
#include <crashy/util/Function.hpp>
#include <sys/uio.h>
#include <unistd.h>

namespace crashy {

bool safeRead(Address address, void* buf, size_t bufSize) noexcept {
    struct iovec local { buf, bufSize };
    struct iovec remote { address.ptr(), bufSize };

    auto n = process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
    return n == (ssize_t)bufSize;
}

// Currently unsupported
std::optional<Address> findFunctionStart(Address instruction, const Image* hintImage) {
    return std::nullopt;
}

}
