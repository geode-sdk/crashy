#pragma once
#include <crashy/util/Platform.hpp>
#include <string_view>
#include <string>
#include <cstddef>
#include <array>
#include <algorithm>

namespace crashy {

// debug.cpp
[[noreturn]] CRASHY_DLL void _istr_xrange(size_t n, size_t cap);

/// Fixed capacity string that does not allocate memory.
template <size_t N>
class InlineString {
public:
    InlineString() = default;

    /// Constructs the string from the given character pointer.
    /// If the given string is longer than the capacity, it will be truncated.
    InlineString(const char* str) noexcept {
        this->assign(str);
    }

    /// Constructs the string from the given string_view
    /// If the given string is longer than the capacity, it will be truncated.
    InlineString(std::string_view str) noexcept {
        this->assign(str);
    }

    /// Constructs the string from the given string
    /// If the given string is longer than the capacity, it will be truncated.
    InlineString(const std::string& str) noexcept {
        this->assign(str);
    }

    InlineString(const InlineString&) noexcept = default;
    InlineString& operator=(const InlineString&) noexcept = default;

    /// Assigns the string from the given string_view
    /// If the given string is longer than the capacity, it will be truncated.
    void assign(std::string_view str) noexcept {
        m_size = std::min(str.size(), N);
        std::copy_n(str.data(), m_size, m_data.data());
        m_data[m_size] = '\0';
    }

    /// Assigns the string from the given character pointer
    /// If the given string is longer than the capacity, it will be truncated.
    void assign(const char* str) noexcept {
        m_size = 0;
        while (*str && m_size < N) {
            m_data[m_size++] = *str++;
        }
        m_data[m_size] = '\0';
    }

    /// Appends the given string_view to the end of this string.
    /// If the resulting string is longer than the capacity, it will be truncated.
    void append(std::string_view str) noexcept {
        size_t toCopy = std::min(str.size(), N - m_size);
        std::copy_n(str.data(), toCopy, m_data.data() + m_size);
        m_size += toCopy;
        m_data[m_size] = '\0';
    }

    /// Appends the given character to the end of this string.
    /// Returns `false` if the string is already at capacity and the character could not be appended.
    bool push_back(char c) noexcept {
        if (m_size < N) {
            m_data[m_size++] = c;
            m_data[m_size] = '\0';
            return true;
        }
        return false;
    }

    operator std::string_view() const noexcept {
        return std::string_view(m_data.data(), m_size);
    }

    const char* c_str() const noexcept {
        return m_data.data();
    }

    size_t size() const noexcept {
        return m_size;
    }

    static size_t capacity() noexcept {
        return N;
    }

    bool empty() const noexcept {
        return m_size == 0;
    }

    auto& operator[](this auto&& self, size_t n) {
        if (n >= self.m_size) {
            self._xrange(n);
        }
        return self.m_data[n];
    }

    auto& at(this auto&& self, size_t n) {
        if (n >= self.m_size) {
            self._xrange(n);
        }
        return self.m_data[n];
    }

    /// Returns a substring, undefined behavior if out of range
    std::string_view substr(size_t pos, size_t count) const {
        size_t start = pos;
        size_t end = start + count;
        if (start > m_size || end > m_size || count > m_size) {
            _xrange(pos);
        }

        return std::string_view(m_data.data() + start, count);
    }

private:
    std::array<char, N + 1> m_data;
    size_t m_size = 0;

    [[noreturn]] void _xrange(size_t n) const {
        _istr_xrange(n, N);
    }
};

template <size_t N>
inline std::string_view format_as(const InlineString<N>& str) {
    return std::string_view(str);
}

}