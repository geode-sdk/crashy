#include <crashy/Error.hpp>

namespace crashy {

std::string_view errorKindName(ErrorKind kind) {
    switch (kind) {
        case ErrorKind::Unimplemented: return "Unimplemented";
        case ErrorKind::Unsupported: return "Unsupported";
        case ErrorKind::Other: return "Other";
    }

    std::unreachable();
}

static std::string_view basicMessage(ErrorKind kind) {
    switch (kind) {
        case ErrorKind::Unimplemented: return "This feature is not yet implemented";
        case ErrorKind::Unsupported: return "This feature is not supported on this platform";
        case ErrorKind::Other: return "An unknown error occurred";
    }

    std::unreachable();
}

Error::Error(ErrorKind kind) noexcept : m_kind(kind) {}
Error::Error(ErrorKind kind, std::string message) : m_kind(kind), m_message(std::move(message)) {}

std::string Error::toString() const {
    if (this->hasMessage()) {
        return fmt::format("{}: {}", errorKindName(m_kind), m_message);
    } else {
        return fmt::format("{}: {}", errorKindName(m_kind), basicMessage(m_kind));
    }
}

bool Error::operator==(ErrorKind kind) const noexcept {
    return m_kind == kind;
}

bool operator==(ErrorKind kind, const Error& error) noexcept {
    return error == kind;
}

}