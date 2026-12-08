#pragma once
#include <crashy/util/Platform.hpp>
#include <asp/ptr/BoxedString.hpp>
#include <string>

namespace crashy {

struct DemanglerOptions {
    /// If `true`, demangles the input strings as classes, otherwise as function symbols.
    bool isClass = false;
    /// If `true`, returns empty string on failure, otherwise returns mangled string
    bool emptyOnFailure = false;
    /// If `true`, on supported platforms this will skip demangling a lot of detail such as access specifiers, calling conventions, return types, etc.
    bool brief = false;

    /// Reserved for future expansion
    uint8_t _reserved_[61] = {0};
};

struct CRASHY_DLL Demangler {
    Demangler(DemanglerOptions options = {}) : m_options(options) {}

    void setOptions(DemanglerOptions options) {
        m_options = options;
    }

    /// Demangles the symbol into the provided buffer, returning length.
    /// This does NOT null terminate the string in the buffer.
    size_t demangle(const char* mangledName, char* outBuf, size_t outBufSize) const;

    /// Demangles the symbol into an std::string
    std::string demangle(const char* mangledName) const {
        char buf[1024];
        size_t len = this->demangle(mangledName, buf, sizeof(buf));
        return std::string{buf, len};
    }

    /// Demangles the symbol into an asp::BoxedString
    asp::BoxedString demangleBoxed(const char* mangledName) const {
        char buf[1024];
        size_t len = this->demangle(mangledName, buf, sizeof(buf));
        return asp::BoxedString{std::string_view{buf, len}};
    }

private:
    DemanglerOptions m_options;
};

/// Tries to demangle the given function name, returns the mangled string on failure.
inline std::string demangleFunction(const char* mangledName) {
    return Demangler({ .isClass = false }).demangle(mangledName);
}

/// Tries to demangle the given class name, returns the mangled string on failure.
inline std::string demangleClass(const char* mangledName) {
    return Demangler({ .isClass = true }).demangle(mangledName);
}

}
