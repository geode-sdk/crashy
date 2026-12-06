#include <crashy/builtin/android/AndroidAbortClassifier.hpp>
#include <platform/android/AndroidBackend.hpp>
#include <crashy/util/demangle.hpp>

namespace crashy {

/// Source: https://cs.android.com/android/platform/superproject/main/+/main:bionic/libc/bionic/android_set_abort_message.cpp
struct abort_message_t {
    uint64_t magic1;
    uint64_t magic2;
    size_t size;
    char msg[0];
};

static AndroidBackend* backend(CrashHandler::Impl* impl) {
    return static_cast<AndroidBackend*>(impl->m_backend.get());
}

bool AndroidAbortClassifier::classify(CrashContext& ctx, ExceptionInfo& info) noexcept {
    if (info.kind != ExceptionKind::Abort) return false;

    auto maps = backend(CrashHandler::Impl::get())->maps();
    if (!maps) return false;

    for (size_t i = 0; i < maps->Total(); i++) {
        auto map = maps->Get(i);
        if (map->name() != "[anon:abort message]") continue;

        auto start = (abort_message_t const*)map->start();
        if (start->magic1 != 0xb18e40886ac388f0ULL || start->magic2 != 0xc6dfba755a1de0b5ULL) {
            continue;
        }

        ctx.exceptionDescription = fmt::format("Program aborted with message: {}", start->msg);
        return true;
    }

    return false;
}

int AndroidAbortClassifier::priority() const noexcept {
    return 50;
}

}
