#include <util/thread.hpp>
#include <unistd.h>

namespace crashy {

uint64_t getThreadId() {
    return (uint64_t)gettid();
}

}
