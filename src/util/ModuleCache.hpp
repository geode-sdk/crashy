#pragma once
#include <crashy/util/Address.hpp>
#include <unordered_map>

namespace crashy {

template <typename M>
struct ModuleCache {
    /// Gets or creates a module with given base address
    M& get(Address base) {
        auto [it, _] = m_modules.try_emplace(base, base);
        return it->second;
    }

private:
    std::unordered_map<Address, M> m_modules;
};

}
