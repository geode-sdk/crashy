#include <util/thread.hpp>
#include <pthread.h>
#include <mach/mach.h>

namespace crashy {

uint64_t getThreadId() {
    uint64_t tid;
    pthread_threadid_np(nullptr, &tid);
    return tid;
}

uintptr_t getThreadHandle() {
    return (uintptr_t)mach_thread_self();
}

}
