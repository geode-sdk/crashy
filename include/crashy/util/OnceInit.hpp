#pragma once
#include <crashy/util/Assert.hpp>
#include <optional>

namespace crashy {

/// Wrapper for a value that can be initialized only once, and after that is immutable.
/// Attempting to assign to it again will result in an assertion.
template <typename T>
class OnceInit {
public:
    const std::optional<T>& get() const {
        return m_value;
    }

    bool initialized() const {
        return m_value.has_value();
    }

    const T& getUnchecked() const {
        CRASHY_ASSERT(m_value);
        return *m_value;
    }

    /// Returns a mutable reference to the inner value, if set
    T& getUncheckedMutableUnsafe() {
        CRASHY_ASSERT(m_value);
        return *m_value;
    }

    const T& set(const T& value) {
        CRASHY_ASSERT(!m_value);
        m_value = value;
        return *m_value;
    }

    const T& set(T&& value) {
        CRASHY_ASSERT(!m_value);
        m_value = std::move(value);
        return *m_value;
    }

    template <typename... Args>
    const T& emplace(Args&&... args) {
        CRASHY_ASSERT(!m_value);
        m_value.emplace(std::forward<Args>(args)...);
        return *m_value;
    }

private:
    std::optional<T> m_value;
};

}