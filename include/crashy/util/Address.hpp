#pragma once
#include <cstdint>
#include <cstddef>
#include <compare>
#include <concepts>
#include <fmt/format.h>

namespace crashy {

struct RVA;

/// Represents an opaque memory address, is a unified replacement to uintptr_t and void*
struct Address {
    uintptr_t value = 0;

    Address() = default;
    Address(uintptr_t value) : value(value) {}
    Address(const void* ptr) : value((uintptr_t)ptr) {}
    Address(std::nullptr_t) : value(0) {}

    explicit operator bool() const {
        return value != 0;
    }

    operator uintptr_t() const {
        return value;
    }

    operator const void*() const {
        return (const void*)value;
    }

    Address add(ptrdiff_t offset) const {
        return Address(value + offset);
    }

    template <std::integral T>
    Address operator+(T offset) const {
        return this->add(static_cast<ptrdiff_t>(offset));
    }

    Address& operator+=(ptrdiff_t offset) {
        value += offset;
        return *this;
    }

    Address sub(ptrdiff_t offset) const {
        return Address(value - offset);
    }

    ptrdiff_t sub(Address other) const {
        return static_cast<ptrdiff_t>(value - other.value);
    }

    template <std::integral T>
    Address operator-(T offset) const {
        return this->sub(static_cast<ptrdiff_t>(offset));
    }

    Address& operator-=(ptrdiff_t offset) {
        value -= offset;
        return *this;
    }

    /// Returns the signed distance between two addresses
    ptrdiff_t operator-(Address other) const {
        return static_cast<ptrdiff_t>(value - other.value);
    }

    template <typename T = void>
    T* ptr() const {
        return (T*)value;
    }

    template <typename T>
    T read() const {
        return *(T*)value;
    }

    /// Resolves the provided to an absolute address using `this` as a base
    Address resolve(RVA rva) const;

    /// Returns absolute distance between two addresses
    uintptr_t distance(Address other) const {
        return value > other.value ? value - other.value : other.value - value;
    }

    bool operator==(Address other) const {
        return value == other.value;
    }

    std::strong_ordering operator<=>(Address other) const {
        return value <=> other.value;
    }

    bool isAlignedTo(size_t alignment) const {
        return (value % alignment) == 0;
    }

    /// Returns if the given address is within the range [low, high)
    static bool within(Address address, Address low, Address high) {
        return address >= low && address < high;
    }
};

/// Helper typedef to reduce confusion
struct RVA {
    uint64_t value = 0;

    RVA() = default;
    RVA(uint64_t value) : value(value) {}
    RVA(Address) = delete;

    explicit operator bool() const {
        return value != 0;
    }

    operator uint64_t() const {
        return value;
    }

    operator Address() = delete;

    RVA add(ptrdiff_t offset) const {
        return RVA(value + offset);
    }

    template <std::integral T>
    RVA operator+(T offset) const {
        return this->add(static_cast<ptrdiff_t>(offset));
    }

    RVA& operator+=(ptrdiff_t offset) {
        value += offset;
        return *this;
    }

    RVA sub(ptrdiff_t offset) const {
        return RVA(value - offset);
    }

    ptrdiff_t sub(RVA other) const {
        return static_cast<ptrdiff_t>(value - other.value);
    }

    template <std::integral T>
    RVA operator-(T offset) const {
        return this->sub(static_cast<ptrdiff_t>(offset));
    }

    RVA& operator-=(ptrdiff_t offset) {
        value -= offset;
        return *this;
    }

    /// Returns the signed distance between two rvas
    ptrdiff_t operator-(RVA other) const {
        return static_cast<ptrdiff_t>(value - other.value);
    }

    /// Resolves this RVA to an absolute address using a base address
    Address resolve(Address base) const {
        return base.add(value);
    }

    /// Returns absolute distance between two rvas
    uintptr_t distance(RVA other) const {
        return value > other.value ? value - other.value : other.value - value;
    }

    bool operator==(RVA other) const {
        return value == other.value;
    }

    std::strong_ordering operator<=>(RVA other) const {
        return value <=> other.value;
    }

    bool isAlignedTo(size_t alignment) const {
        return (value % alignment) == 0;
    }

    /// Returns if the given rva is within the range [low, high)
    static bool within(RVA address, RVA low, RVA high) {
        return address >= low && address < high;
    }
};

inline Address Address::resolve(RVA rva) const {
    return this->add(rva);
}

/// Represents an address range represented as [low, high), used to represent memory / image ranges
struct AddressRange {
    Address low;
    Address high;

    AddressRange() = default;
    explicit AddressRange(Address low, Address high) : low(low), high(high) {}
    explicit AddressRange(Address low, size_t size) : low(low), high(low.add(size)) {}

    operator bool() const {
        return low != Address{} && high != Address{};
    }

    bool contains(Address address) const {
        return Address::within(address, low, high);
    }

    bool operator==(const AddressRange& other) const = default;
};

/// Represents an RVA range represented as [low, high)
struct RVARange {
    RVA low;
    RVA high;

    RVARange() = default;
    explicit RVARange(RVA low, RVA high) : low(low), high(high) {}

    bool contains(RVA rva) const {
        return rva >= low && rva < high;
    }

    bool operator==(const RVARange& other) const = default;
};

}

template <>
struct fmt::formatter<crashy::Address> {
    fmt::formatter<uintptr_t> m_underlying;
    bool m_explicitSpec = false;

    constexpr auto parse(fmt::format_parse_context& ctx) {
        auto it = ctx.begin();
        m_explicitSpec = it != ctx.end() && *it != '}';
        return m_underlying.parse(ctx);
    }

    template <typename Ctx>
    auto format(crashy::Address address, Ctx& ctx) const {
        if (!m_explicitSpec) {
            // use 0x1234 form by default
            return fmt::format_to(ctx.out(), "0x{:x}", address.value);
        }
        return m_underlying.format(address.value, ctx);
    }
};

template <>
struct std::hash<crashy::Address> {
    size_t operator()(crashy::Address address) const noexcept {
        return std::hash<uintptr_t>{}(address.value);
    }
};
