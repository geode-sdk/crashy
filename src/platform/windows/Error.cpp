#include <crashy/Error.hpp>
#include <Windows.h>

namespace crashy {

ErrorKind Error::osErrorToKind(int64_t error) {
    switch ((DWORD)error) {
        case ERROR_ACCESS_DENIED:
        case ERROR_NETWORK_ACCESS_DENIED:
        case ERROR_CANT_ACCESS_FILE:
            return ErrorKind::PermissionDenied;
        case ERROR_INVALID_FUNCTION:
        case ERROR_INVALID_PARAMETER:
        case ERROR_INVALID_FLAGS:
        case ERROR_BAD_ARGUMENTS:
        case ERROR_INVALID_HANDLE:
            return ErrorKind::InvalidInput;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
            return ErrorKind::OutOfMemory;
        default:
            return ErrorKind::Other;
    }
}

std::string Error::osErrorMessage(int64_t error) {
    LPSTR buffer = nullptr;
    DWORD size = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        error,
        MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US),
        (LPSTR)&buffer,
        0,
        nullptr
    );

    if (size == 0 || !buffer) {
        return "";
    }

    std::string message(buffer, size);
    LocalFree(buffer);

    while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
        message.pop_back();
    }

    return message;
}

Error Error::fromLastOsError(std::string context) {
    return fromOsError(GetLastError(), std::move(context));
}

}