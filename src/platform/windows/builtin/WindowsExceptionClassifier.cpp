#include <crashy/builtin/windows/WindowsExceptionClassifier.hpp>
#include <crashy/util/Demangle.hpp>
#include <platform/windows/WindowsBackend.hpp>
#include <util/debug.hpp>
#include "ehdata_structs.hpp"

namespace crashy {

// the error code wine raises when a non-existent imported function gets invoked
static constexpr uint32_t EXCEPTION_WINE_STUB = 0x80000100;

template <typename T, typename U>
static std::add_const_t<std::decay_t<T>> rebaseAndCast(intptr_t base, U value) {
    // U value -> const T* (base+value)
    return reinterpret_cast<std::add_const_t<std::decay_t<T>>>(base + (ptrdiff_t)(value));
}

static void classifyCppException(CrashContext& ctx, WindowsExceptionData* data) {
    // This executes when a C++ exception was thrown and not handled.
    // https://devblogs.microsoft.com/oldnewthing/20100730-00/?p=13273
    // handling code is partially taken from https://github.com/gnustep/libobjc2/blob/377a81d23778400b5306ee490451ed68b6e8db81/eh_win32_msvc.cc#L244

    auto params = data->parameters();
    CRASHY_ASSERT(params.size() >= 3);

    // since you can throw virtually anything, we need to figure out if it's an std::exception* or not
    bool isStdException = false;

    auto exceptionObject = params[1];

    // 0 on 32-bit, dll offset on 64-bit
    intptr_t imageBase = params.size() >= 4 ? static_cast<intptr_t>(params[3]) : 0;

    auto* throwInfo = reinterpret_cast<_MSVC_ThrowInfo*>(params[2]);

    std::string excString;
    if (!throwInfo || !throwInfo->pCatchableTypeArray) {
        excString = "C++ exception: <no SEH data available about the thrown exception>";
    } else {
        auto* catchableTypeArray = rebaseAndCast<_MSVC_CatchableTypeArray*>(imageBase, throwInfo->pCatchableTypeArray);
        auto ctaSize = catchableTypeArray->nCatchableTypes;
        const char* targetName = nullptr;

        for (int i = 0; i < ctaSize; i++) {
            auto* catchableType = rebaseAndCast<_MSVC_CatchableType*>(imageBase, catchableTypeArray->arrayOfCatchableTypes[i]);
            auto* ctDescriptor = rebaseAndCast<_MSVC_TypeDescriptor*>(imageBase, catchableType->pType);
            const char* classname = ctDescriptor->name;

            if (i == 0) {
                targetName = classname;
            }

            if (strcmp(classname, ".?AVexception@std@@") == 0) {
                isStdException = true;
                break;
            }
        }

        // demangle the name of the thrown object
        std::string demangledName;

        if (targetName && targetName[0] != '\0' && targetName[1] != '\0') {
            demangledName = demangleClass(targetName);
        }

        if (demangledName.empty()) {
            demangledName = "<Unknown type>";
        }

        if (isStdException) {
            std::exception* excObject = reinterpret_cast<std::exception*>(exceptionObject);
            excString = fmt::format("C++ Exception: {}(\"{}\")", demangledName, excObject->what());
        } else {
            excString = fmt::format("C++ Exception: type '{}'", demangledName);
        }
    }

    ctx.exception.kind = ExceptionKind::CppException;
    ctx.exceptionDescription = std::move(excString);
}

static void classifyWineStub(CrashContext& ctx, WindowsExceptionData* data) {
    auto params = data->parameters();
    CRASHY_ASSERT(params.size() >= 2);

    auto dll = reinterpret_cast<const char*>(params[0]);
    auto function = reinterpret_cast<const char*>(params[1]);

    auto demangled = demangleFunction(function);
    ctx.exceptionDescription = fmt::format("Attempted to invoke a non-existent function: {} (not found in {})", demangled, dll);
}

static void classifyAccessViolation(CrashContext& ctx, WindowsExceptionData* data) {
    auto params = data->parameters();
    if (params.size() < 2) return;

    std::string_view what;
    switch (params[0]) {
        case 0: what = "read from memory"; break;
        case 1: what = "write to memory"; break;
        case 8: what = "execute memory (DEP violation)"; break;
        default: what = "???"; break;
    }

    ctx.exceptionDescription = fmt::format(
        "Failed to {} at 0x{:X}",
        what, params[1]
    );
}

static bool classifySynthesizedException(CrashContext& ctx, WindowsExceptionData* data) {
    if (ctx.exception.kind == ExceptionKind::Abort) {
        if (!ctx.exception.exceptionCause.empty()) {
            ctx.exceptionDescription = fmt::format("Program aborted: {}", ctx.exception.exceptionCause);
        } else {
            ctx.exceptionDescription = "Program aborted";
        }
        return true;
    }

    return false;
}

WindowsExceptionClassifier::WindowsExceptionClassifier() = default;

WindowsExceptionClassifier::~WindowsExceptionClassifier() = default;

bool WindowsExceptionClassifier::classify(CrashContext& ctx, ExceptionInfo& info) {
    auto data = static_cast<WindowsExceptionData*>(ctx.exception.nativeData);
    CRASHY_ASSERT(data);

    auto code = info.nativeCode;
    switch (code) {
        case 0: {
            // can happen on abort
            return classifySynthesizedException(ctx, data);
        } break;
        case CPP_EXCEPTION_NUMBER: {
            classifyCppException(ctx, data);
        } break;
        case EXCEPTION_WINE_STUB: {
            classifyWineStub(ctx, data);
        } break;
        case EXCEPTION_ACCESS_VIOLATION: {
            classifyAccessViolation(ctx, data);
        } break;

        default: return false;
    }

    return true;
}

int WindowsExceptionClassifier::priority() const noexcept {
    return Priority::Builtin;
}

}