#pragma once
#include <string>

namespace crashy {

/// Tries to demangle the given function name, returns the mangled string on failure.
std::string demangleFunction(const char* mangledName);
/// Tries to demangle the given class name, returns the mangled string on failure.
std::string demangleClass(const char* mangledName);

}

