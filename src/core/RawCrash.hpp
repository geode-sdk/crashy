#pragma once
#include <crashy/Types.hpp>

namespace crashy {

struct RawCrash {
    ExceptionKind kind = ExceptionKind::Other;
    uint32_t nativeCode = 0;
    int32_t nativeSubcode = 0;
    const void* instructionAddress = nullptr;
    const void* faultAddress = nullptr;
    const void* nativeContext = nullptr;
    const void* nativeInfo = nullptr;

    uint64_t threadId = 0;
    uintptr_t threadHandle = 0;

    // 1 = first crash, 2 = handler crash
    uint8_t reentryLevel = 1;
};

}
