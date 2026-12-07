#pragma once
#include <crashy/Types.hpp>
#include <crashy/util/InlineString.hpp>

namespace crashy {

struct RawCrash {
    ExceptionKind kind = ExceptionKind::Other;
    uint32_t nativeCode = 0;
    int32_t nativeSubcode = 0;
    Address instructionAddress;
    Address faultAddress;
    const void* nativeContext = nullptr;
    const void* nativeInfo = nullptr;
    const UserException* userExceptionInfo = nullptr;
    /// Additional information about the direct cause of an exception.
    /// This can be an abort message or a reason like "pure virtual called".
    InlineString<256> exceptionCause;

    uint64_t threadId = 0;
    uintptr_t threadHandle = 0;

    // 1 = first crash, 2 = handler crash
    uint8_t reentrancy = 0;
    uint8_t skipFrames = 0;

    // raw backtrace frames
#ifndef CRASHY_IS_WINDOWS
    uint16_t frameCount = 0;
    std::array<Address, 128> frames;
#else
    StackBounds stackBounds;
#endif
    bool framesOverflow = false;
};

}
