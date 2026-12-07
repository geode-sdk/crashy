#pragma once
#include "Address.hpp"
#include <optional>

namespace crashy {

/// Given an absolute address to an instruction, attempts to find the start of the function that contains it.
/// If the address cannot be precisely determined, returns `std::nullopt`.
std::optional<Address> findFunctionStart(Address instruction);

}
