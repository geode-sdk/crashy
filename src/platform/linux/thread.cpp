#include <util/thread.hpp>
#include <pthread.h>
#include <unistd.h>

namespace crashy {

uint64_t getThreadId() {
    return (uint64_t)gettid();
}

uintptr_t getThreadHandle() {
    return (uintptr_t)pthread_self();
}

}
