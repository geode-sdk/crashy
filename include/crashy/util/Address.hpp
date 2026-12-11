#pragma once
#include <cstdint>
#include <cstddef>
#include <compare>
#include <concepts>
#include <fmt/format.h>

namespace crashy {

struct RVA;
struct Address;

template <typename D, typename T>
struct Integer {
    T value = 0;

    Integer() = default;
    Integer(T value) : value(value) {}

    explicit operator bool() const {
        return value != 0;
    }

    operator T() const {
        return value;
    }

    D add(ptrdiff_t offset) const {
        return D(value + offset);
    }

    template <std::integral Y>
    D operator+(Y offset) const {
        return this->add(static_cast<ptrdiff_t>(offset));
    }

    D& operator+=(this D& self, ptrdiff_t offset) {
        self.value += offset;
        return self;
    }

    D sub(ptrdiff_t offset) const {
        return D(value - offset);
    }

    ptrdiff_t sub(D other) const {
        return static_cast<ptrdiff_t>(value - other.value);
    }

    template <std::integral Y>
    D operator-(Y offset) const {
        return this->sub(static_cast<ptrdiff_t>(offset));
    }

    D& operator-=(this D& self, ptrdiff_t offset) {
        self.value -= offset;
        return self;
    }

    /// Returns the signed distance between two integers
    ptrdiff_t operator-(D other) const {
        return static_cast<ptrdiff_t>(value - other.value);
    }

    /// Returns absolute distance between two integers
    uintptr_t distance(D other) const {
        return value > other.value ? value - other.value : other.value - value;
    }

    bool operator==(this const D& self, const D& other) {
        return self.value == other.value;
    }

    template <std::integral Y>
    bool operator==(this const D& self, Y other) {
        return self.value == static_cast<T>(other);
    }

    std::strong_ordering operator<=>(this const D& self, const D& other) {
        return self.value <=> other.value;
    }

    template <std::integral Y>
    std::strong_ordering operator<=>(this const D& self, Y other) {
        return self.value <=> static_cast<T>(other);
    }

    bool isAlignedTo(T alignment) const {
        return (value % alignment) == 0;
    }
};

/// Represents an opaque memory address, is a unified replacement to uintptr_t and void*
struct Address : Integer<Address, uintptr_t> {
    using Integer::Integer;

    Address(RVA) = delete;
    Address(const void* ptr) : Integer((uintptr_t)ptr) {}
    Address(std::nullptr_t) : Integer(0) {}

    operator RVA() = delete;

    operator const void*() const {
        return (const void*)value;
    }

    template <typename T = void>
    T* ptr() const {
        return (T*)value;
    }

    template <typename T>
    T& read() const {
        return *(T*)value;
    }

    /// Resolves the provided to an absolute address using `this` as a base
    Address resolve(RVA rva) const;

    /// Returns if the given address is within the range [low, high)
    static bool within(Address address, Address low, Address high) {
        return address >= low && address < high;
    }
};

/// Helper typedef to reduce confusion
struct RVA : Integer<RVA, uint64_t> {
    using Integer::Integer;

    RVA(Address) = delete;

    operator Address() = delete;

    /// Resolves this RVA to an absolute address using a base address
    Address resolve(Address base) const {
        return base.add(value);
    }

    /// Returns if the given rva is within the range [low, high)
    static bool within(RVA rva, RVA low, RVA high) {
        return rva >= low && rva < high;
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

template <>
struct std::hash<crashy::RVA> {
    size_t operator()(crashy::RVA address) const noexcept {
        return std::hash<uint64_t>{}(address.value);
    }
};
