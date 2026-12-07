#include <crashy/Error.hpp>

namespace crashy {

std::string_view errorKindName(ErrorKind kind) {
    switch (kind) {
        case ErrorKind::Other: return "Other";
        case ErrorKind::Unimplemented: return "Unimplemented";
        case ErrorKind::Unsupported: return "Unsupported";
        case ErrorKind::OutOfMemory: return "OutOfMemory";
        case ErrorKind::PermissionDenied: return "PermissionDenied";
        case ErrorKind::InvalidInput: return "InvalidInput";
        case ErrorKind::SymbolPathTooLong: return "SymbolPathTooLong";
    }

    std::unreachable();
}

static std::string_view basicMessage(ErrorKind kind) {
    switch (kind) {
        case ErrorKind::Other: return "An unknown error occurred";
        case ErrorKind::Unimplemented: return "This feature is not yet implemented";
        case ErrorKind::Unsupported: return "This feature is not supported on this platform";
        case ErrorKind::OutOfMemory: return "The system ran out of memory";
        case ErrorKind::PermissionDenied: return "Permission denied";
        case ErrorKind::InvalidInput: return "Invalid input";
        case ErrorKind::SymbolPathTooLong: return "The symbol path for SymInitialize is too long as a result of too many search paths being added";
    }

    std::unreachable();
}

Error::Error(ErrorKind kind) noexcept : m_kind(kind) {}
Error::Error(ErrorKind kind, std::string message) : m_kind(kind), m_message(std::move(message)) {}

Error Error::fromOsError(int64_t code, std::string context) {
    auto kind = osErrorToKind(code);
    auto osMessage = osErrorMessage(code);
    if (context.empty()) {
        return Error(kind, std::move(osMessage));
    } else {
        return Error(kind, fmt::format("{}: {}", context, osMessage));
    }
}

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