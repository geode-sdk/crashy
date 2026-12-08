#include "AndroidBackend.hpp"
#include "AndroidUnwinder.hpp"
#include <crashy/util/Platform.hpp>
#include <crashy/util/Demangle.hpp>
#include <crashy/builtin/android/AndroidAbortClassifier.hpp>
#include <util/debug.hpp>
#include <unwindstack/Maps.h>
#include <unwindstack/RegsArm64.h>
#include <unwindstack/RegsArm.h>
#include <unwindstack/Unwinder.h>
#include <android/log.h>

using namespace unwindstack;

namespace crashy {

void AndroidBackend::buildRawBacktrace(RawCrash& crash) {
    // do nothing here
}

void AndroidBackend::capture(CrashContext& ctx, const RawCrash& raw, CaptureMode mode) {
    __android_log_print(ANDROID_LOG_WARN, "crashy", "AndroidBackend::capture called");

    m_memory = Memory::CreateProcessMemoryCached(getpid());
    m_maps = std::make_unique<LocalMaps>();
    if (!m_maps->Parse()) {
        CRASHY_DEBUG_LOG("Failed to parse memory maps");
    }

    LinuxBackend::capture(ctx, raw, mode);
}

static std::string nameForMap(const std::shared_ptr<Memory>& memory, MapInfo& map) {
    auto elf = map.GetElf(memory, Regs::CurrentArch());

    std::string name = map.name();
    if (elf) {
        auto soname = elf->GetSoname();
        if (!soname.empty()) {
            name = soname;
        }
    }
    return name;
}

void AndroidBackend::captureImages(CrashContext& ctx) {
    std::vector<Image> images;
    images.reserve(256); // on my device it was around 200, with mods it can be much higher

    Image current{};
    std::string currentName;
    auto commit = [&] {
        if (current.base) {
            images.push_back(std::move(current));
            current = Image{};
            currentName.clear();
        }
    };

    for (auto& map : *m_maps) {
        std::string_view n = map->name();

        // ignore very uninteresting ones
        if (
            n.empty()
            || n == "[page size compat]"
            || n.starts_with("/dev/mali")
            || n.starts_with("/mali")
            || n.starts_with("[anon:")
            || n.starts_with("/dev/__properties__")
            || n.starts_with("/dev/ashmem")
            || n.starts_with("/metadata")
            || n.starts_with("/system/fonts")
            || n.starts_with("/system/usr")
            || n.starts_with("/dmabuf")
            // || n.starts_with("/data/user_de/0/com.geode.launcher/cache")
        ) {
            continue;
        }

        if (map->name() != currentName) {
            // new image, commit the previous one
            commit();
            currentName = map->name();
        }

        // get the human name, base and size if applicable
        // note that current.name is NOT what we have in currentName,
        // currentName will be raw name in maps e.g. split_config.apk,
        // while the current.name() will be the soname if available
        if (current.name.empty()) {
            current.name = nameForMap(m_memory, *map);
        }

        if (!current.base) {
            current.base = map->start();
        }

        current.size = std::max<size_t>(current.size, map->end() - current.base.value);
    }

    commit();
    ctx.setImages(std::move(images));
}

void AndroidBackend::captureStack(CrashContext& ctx, const RawCrash& raw, CaptureMode mode, uint8_t skipFrames) {
    bool skipSymbols = raw.reentrancy > 1;

    auto context = (ucontext_t*)raw.nativeContext;

    auto jit = CreateJitDebug(Regs::CurrentArch(), m_memory);
    auto dex = CreateDexFiles(Regs::CurrentArch(), m_memory);

    AndroidUnwinder unwinder(
        m_maps.get(),
        Regs::CreateFromUcontext(Regs::CurrentArch(), context),
        m_memory,
        mode == CaptureMode::Full ? m_unwindHooks : std::span<AndroidUnwindHook* const>{}
    );

    unwinder.SetArch(Regs::CurrentArch());
    unwinder.SetResolveNames(!skipSymbols);

    unwinder.SetJitDebug(jit.get());
    unwinder.SetDexFiles(dex.get());
    unwinder.Unwind();

    for (int i = 0; i < unwinder.NumFrames(); ++i) {
        auto& frame = unwinder.frames()[i];
        std::string symbol;
        uintptr_t offset = 0;

        if (!frame.function_name.empty()) {
            offset = frame.function_offset;
            symbol = demangleFunction(frame.function_name.c_str());
        }

        StackFrame sframe {
            .address = (uintptr_t)frame.pc,
            .symbol = std::move(symbol),
            .offset = offset
        };

        if (frame.map_info) {
            // try to find the image using map info, more reliable
            std::string name = nameForMap(m_memory, *frame.map_info);

            if (!skipSymbols) {
                sframe.image = ctx.imageByName(name);
            }

            // if there is no map info, it is likely a hook handler and will be handled by the common handler
        }

        if (!sframe.image) {
            sframe.image = ctx.imageFor(sframe.address);
        }

        ctx.frames.push_back(std::move(sframe));
    }

    // set error
    auto error = unwinder.LastError();
    if (error.code == ERROR_MAX_FRAMES_EXCEEDED) {
        ctx.stackTruncation = StackTruncation::TooManyFrames;
    } else if (error.code == ERROR_UNWIND_INFO || error.code == ERROR_INVALID_MAP || error.code == ERROR_REPEATED_FRAME || error.code == ERROR_INVALID_ELF) {
        ctx.stackTruncation = StackTruncation::UnwindFailure;
    } else if (error.code != ERROR_NONE) {
        ctx.stackTruncation = StackTruncation::Other;
    }
}

void AndroidBackend::fallbackSink(const CrashReport& report) {
    __android_log_write(ANDROID_LOG_ERROR, "crashy", "crashy: no sinks registered, printing report to logcat");
    auto text = report.toString();
    __android_log_write(ANDROID_LOG_ERROR, "crashy", text.data());
}

void AndroidBackend::installDefaultProviders(CrashHandler& handler) {
    LinuxBackend::installDefaultProviders(handler);
    handler.addExceptionClassifier(new AndroidAbortClassifier());
}

void AndroidBackend::addUnwindHook(AndroidUnwindHook* hook) {
    m_unwindHooks.push_back(hook);
}

LocalMaps* AndroidBackend::maps() const {
    return m_maps.get();
}

std::unique_ptr<PlatformBackend> createPlatformBackend() {
    return std::make_unique<AndroidBackend>();
}

}
