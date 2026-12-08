#pragma once
#include <crashy/util/Platform.hpp>
#include "Address.hpp"
#include <optional>

namespace crashy {

/// Attempts to safely read memory from the given address into the provided buffer.
/// If the entire read was successful, returns `true`.
/// If the memory could not be read, this function returns `false` rather than crashing the program.
///
/// This function treats the address as volatile, so it guarantees the read is not optimized out by the compiler.
CRASHY_DLL bool safeRead(Address address, void* buf, size_t bufSize) noexcept;

/// Attempts to safely read the given value from the given address, using `safeRead`
/// If the memory could not be read, returns `std::nullopt`
template <typename T> requires std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>
std::optional<T> safeRead(const T* address) noexcept {
    T value;
    if (!safeRead(address, &value, sizeof(T))) {
        return std::nullopt;
    }
    return value;
}

}
