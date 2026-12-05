#include <util/thread.hpp>
#include <Windows.h>

namespace crashy {

uint64_t getThreadId() {
    return (uint64_t)GetCurrentThreadId();
}

}
