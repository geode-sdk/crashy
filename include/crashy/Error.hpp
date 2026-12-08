#pragma once
#include <crashy/util/Platform.hpp>
#include <Geode/Result.hpp>
#include <fmt/format.h>

namespace crashy {

enum class ErrorKind : uint16_t {
    Other,
    Unimplemented,
    Unsupported,
    OutOfMemory,
    PermissionDenied,
    InvalidInput,

    /// The symbol path for SymInitialize is too long as a result of too many search paths being added
    SymbolPathTooLong,
};

CRASHY_DLL std::string_view errorKindName(ErrorKind kind);

class CRASHY_DLL Error {
public:
    Error(ErrorKind kind) noexcept;
    Error(ErrorKind kind, std::string message);

    Error(const Error&) = default;
    Error& operator=(const Error&) = default;
    Error(Error&&) noexcept = default;
    Error& operator=(Error&&) noexcept = default;

    static Error fromLastOsError(std::string context = "");
    static Error fromOsError(int64_t code, std::string context = "");

    template <typename... Args>
    static Error format(ErrorKind kind, fmt::format_string<Args...> fmt, Args&&... args) {
        return Error(kind, fmt::format(fmt, std::forward<Args>(args)...));
    }

    template <typename... Args>
    static Error other(fmt::format_string<Args...> fmt, Args&&... args) {
        return Error(ErrorKind::Other, fmt::format(fmt, std::forward<Args>(args)...));
    }

    ErrorKind kind() const {
        return m_kind;
    }

    std::string_view message() const {
        return m_message;
    }

    bool hasMessage() const {
        return !m_message.empty();
    }

    std::string toString() const;

    operator std::string() const {
        return toString();
    }

    bool operator==(ErrorKind kind) const noexcept;
    friend bool operator==(ErrorKind kind, const Error& error) noexcept;

private:
    ErrorKind m_kind;
    std::string m_message;

    static ErrorKind osErrorToKind(int64_t error);
    static std::string osErrorMessage(int64_t error);
};

inline std::string format_as(const Error& err) {
    return err.toString();
}

inline std::string_view format_as(ErrorKind kind) {
    return errorKindName(kind);
}

inline std::ostream& operator<<(std::ostream& os, const Error& err) {
    return os << err.toString();
}

template <typename T = void>
using Result = geode::Result<T, Error>;
using geode::Ok;
using geode::Err;

template <typename T>
inline Result<T> unimplemented(std::string message = "") {
    return Err(Error(ErrorKind::Unimplemented, std::move(message)));
}

}
