#include <util/thread.hpp>
#include <Windows.h>

namespace crashy {

uint64_t getThreadId() {
    return (uint64_t)GetCurrentThreadId();
}

uintptr_t getThreadHandle() {
    // GetCurrentThread returns a pseudo handle that is useless for us
    return (uintptr_t)OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, GetCurrentThreadId());
}

}
