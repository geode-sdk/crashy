#include <crashy/Error.hpp>

namespace crashy {

ErrorKind Error::osErrorToKind(int64_t error) {
    switch (error) {
        case EACCES:
        case EPERM:
            return ErrorKind::PermissionDenied;
        case EINVAL:
            return ErrorKind::InvalidInput;
        case ENOMEM:
            return ErrorKind::OutOfMemory;
        default:
            return ErrorKind::Other;
    }
}

std::string Error::osErrorMessage(int64_t error) {
    return strerror((int)error);
}

Error Error::fromLastOsError(std::string context) {
    return fromOsError(errno, std::move(context));
}

}
