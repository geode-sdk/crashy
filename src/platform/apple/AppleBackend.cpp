#include "AppleBackend.hpp"
#include <crashy/util/Platform.hpp>
#include <asp/fs.hpp>
#include <util/debug.hpp>
#include <pthread.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach-o/dyld_images.h>
#include <mach-o/dyld.h>
#include <pthread/stack_np.h>
#include <os/log.h>

namespace crashy {

static constexpr size_t MAX_STACK_FRAMES = 128;

static UserException* g_curUserException;

AppleBackend* AppleBackend::get() {
    auto handler = CrashHandler::Impl::get();
    if (!handler) return nullptr;

    return static_cast<AppleBackend*>(handler->m_backend.get());
}

AddressRange AppleBackend::getCurrentStackBounds() {
    auto high = (uintptr_t)pthread_get_stackaddr_np(pthread_self());
    auto low = high - pthread_get_stacksize_np(pthread_self());
    return AddressRange(low, high);
}

Address AppleBackend::getPC(ucontext_t* context) {
#ifdef CRASHY_ARCH_X64
    return context->uc_mcontext->__ss.__rip;
#elif defined(CRASHY_ARCH_ARM64)
    return context->uc_mcontext->__ss.__pc;
#else
#error Unsupported architecture
#endif
}

Address AppleBackend::getSP(ucontext_t* context) {
#ifdef CRASHY_ARCH_X64
    return context->uc_mcontext->__ss.__rsp;
#elif defined(CRASHY_ARCH_ARM64)
    return context->uc_mcontext->__ss.__sp;
#else
#error Unsupported architecture
#endif
}

// _Unwind_Backtrace seems to not handle hook handlers correctly on mac/ios, so reimplement frame walking
void AppleBackend::buildRawBacktrace(RawCrash& crash) {}

void AppleBackend::captureStack(CrashContext& ctx, const RawCrash& raw, CaptureMode mode, uint8_t skipFrames) {
    auto* ucx = (ucontext_t*)raw.nativeContext;
    auto& ss = ucx->uc_mcontext->__ss;
    auto bounds = raw.stackBounds;

    // frame 0: the faulting instruction itself
    ctx.pushFrame(raw.instructionAddress);

#ifdef CRASHY_ARCH_ARM64
    Address fp = ss.__fp;
#else
    Address fp = ss.__rbp;
#endif

    while (true) {
        if (!bounds.contains(fp) || !fp.isAlignedTo(8)) {
            ctx.stackTruncation = StackTruncation::UnwindFailure;
            break;
        }

        uintptr_t ret = 0;
        uintptr_t next = pthread_stack_frame_decode_np(fp.value, &ret);

        if (!ret) break;

        // convert the return address to call site
        auto addr = ret - 1;
        if (ctx.frames.size() < MAX_STACK_FRAMES) {
            ctx.pushFrame(addr);
        } else {
            ctx.stackTruncation = StackTruncation::TooManyFrames;
            break;
        }

        if (next <= fp.value) break;
        fp = next;
    }
}

void AppleBackend::captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) {
    // thread handle is a mach send port
    auto port = (mach_port_t)rawCrash.threadHandle;

    thread_extended_info_data_t info{};
    mach_msg_type_number_t count = THREAD_EXTENDED_INFO_COUNT;
    if (thread_info(port, THREAD_EXTENDED_INFO, (thread_info_t)&info, &count) == KERN_SUCCESS) {
        ctx.threadName = info.pth_name;
    } else {
        ctx.threadName = fmt::format("Thread {}", rawCrash.threadId);
    }
}

void AppleBackend::captureRegisters(CrashContext& ctx, const ucontext_t& context) {
    using enum RegisterName;
    auto& ss = context.uc_mcontext->__ss;
    auto reg = [&](RegisterName name, uintptr_t value) {
        ctx.registers.push_back({
            .name = name,
            .value = value,
        });
    };

#ifdef CRASHY_ARCH_X64
    reg(Rax, ss.__rax);
    reg(Rbx, ss.__rbx);
    reg(Rcx, ss.__rcx);
    reg(Rdx, ss.__rdx);
    reg(Rsi, ss.__rsi);
    reg(Rdi, ss.__rdi);
    reg(Rsp, ss.__rsp);
    reg(Rbp, ss.__rbp);
    reg(R8, ss.__r8);
    reg(R9, ss.__r9);
    reg(R10, ss.__r10);
    reg(R11, ss.__r11);
    reg(R12, ss.__r12);
    reg(R13, ss.__r13);
    reg(R14, ss.__r14);
    reg(R15, ss.__r15);
    reg(Rip, ss.__rip);
    reg(Rflags, ss.__rflags);
#elif defined(CRASHY_ARCH_ARM64)
    reg(X0, ss.__x[0]);
    reg(X1, ss.__x[1]);
    reg(X2, ss.__x[2]);
    reg(X3, ss.__x[3]);
    reg(X4, ss.__x[4]);
    reg(X5, ss.__x[5]);
    reg(X6, ss.__x[6]);
    reg(X7, ss.__x[7]);
    reg(X8, ss.__x[8]);
    reg(X9, ss.__x[9]);
    reg(X10, ss.__x[10]);
    reg(X11, ss.__x[11]);
    reg(X12, ss.__x[12]);
    reg(X13, ss.__x[13]);
    reg(X14, ss.__x[14]);
    reg(X15, ss.__x[15]);
    reg(X16, ss.__x[16]);
    reg(X17, ss.__x[17]);
    reg(X18, ss.__x[18]);
    reg(X19, ss.__x[19]);
    reg(X20, ss.__x[20]);
    reg(X21, ss.__x[21]);
    reg(X22, ss.__x[22]);
    reg(X23, ss.__x[23]);
    reg(X24, ss.__x[24]);
    reg(X25, ss.__x[25]);
    reg(X26, ss.__x[26]);
    reg(X27, ss.__x[27]);
    reg(X28, ss.__x[28]);
    reg(Fp, ss.__fp);
    reg(Lr, ss.__lr);
    reg(Sp, ss.__sp);
    reg(Pc, ss.__pc);
    reg(Cpsr, ss.__cpsr);
#else
#error Unsupported architecture
#endif
}

// https://stackoverflow.com/questions/28846503/getting-sizeofimage-and-entrypoint-of-dylib-module
static size_t getImageSize(struct mach_header_64 const* header) {
    if (header == nullptr) {
        return 0;
    }
    size_t sz = 0;

    auto lc = (struct load_command const*) (header + 1);
    for (uint32_t i = 0; i < header->ncmds; i++) {
        auto seg = (struct segment_command_64 const*) lc;
        if (lc->cmd == LC_SEGMENT_64 && strcmp(seg->segname, SEG_PAGEZERO) != 0) {
            sz += seg->vmsize; // Size of segments
        }
        lc = (struct load_command const*) ((char *) lc + lc->cmdsize);
    }
    return sz;
}


void AppleBackend::captureImages(CrashContext& ctx) {
    std::vector<Image> images;

    struct task_dyld_info dyldInfo;
    mach_msg_type_number_t count = TASK_DYLD_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_DYLD_INFO, (task_info_t)&dyldInfo, &count) == KERN_SUCCESS) {
        struct dyld_all_image_infos* imageInfos = (struct dyld_all_image_infos*)dyldInfo.all_image_info_addr;

        for (size_t i = 0; i < imageInfos->infoArrayCount; ++i) {
            auto img = imageInfos->infoArray[i];
            images.push_back(Image {
                .base = Address{img.imageLoadAddress},
                .size = getImageSize((struct mach_header_64 const*)img.imageLoadAddress),
                .name = img.imageFilePath,
            });
        }
    }

    ctx.setImages(std::move(images));
}

ExceptionKind AppleBackend::signalToExceptionKind(int signal, siginfo_t* info, ucontext_t* context) {
    if (g_curUserException) {
        return ExceptionKind::User;
    }

    return UnixBackend::signalToExceptionKind(signal, info, context);
}

void AppleBackend::buildRawCrash(RawCrash& crash, int signal, siginfo_t* signalInfo, ucontext_t* context) {
    UnixBackend::buildRawCrash(crash, signal, signalInfo, context);

    crash.stackBounds = this->getCurrentStackBounds();

    // recover our exception pointer
    if (crash.kind == ExceptionKind::User) {
        crash.userExceptionInfo = g_curUserException;
    }
}

void AppleBackend::triggerCrash(UserException info) {
    g_curUserException = &info;

    if (pthread_kill(pthread_self(), SIGABRT) != 0) {
        CRASHY_DEBUG_LOG("Failed to send SIGABRT to self!");
    }

    g_curUserException = nullptr;

    // do a regular abort on failure
    std::abort();
}

void AppleBackend::fallbackSink(const CrashReport& report) {
    static auto log = os_log_create("crashy", "fallback-sink");
    os_log_with_type(log, OS_LOG_TYPE_ERROR, "crashy: no sinks registered, printing report to logcat");
    auto text = report.toString();
    for (auto line : asp::iter::lines(text)) {
        std::string str{line};
        os_log_with_type(log, OS_LOG_TYPE_ERROR, "%{public}s", str.c_str());
    }
}

// fun stuff

static uint64_t decodeULEB128(const uint8_t*& p) {
    uint64_t result = 0;
    uint64_t shift = 0;
    do {
        result |= (uint64_t(*p & 0x7f) << shift);
        shift += 7;
    } while (*p++ & 0x80);
    return result;
}

MachOModule const& AppleBackend::getMachModule(Address imageBase) {
    auto [it, inserted] = m_modules.try_emplace(imageBase);
    if (inserted) {
        this->initModule(it->second, imageBase);
    }

    return it->second;
}

static bool isCodeSection(const section_64& section) {
    if ((section.flags & SECTION_TYPE) != S_REGULAR) {
        // __stubs
        return false;
    }

    if (!(section.flags & (S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS))) {
        // __const, __unwind_info, etc.
        return false;
    }

    if (section.flags & S_ATTR_DEBUG) {
        // debug data
        return false;
    }

    return section.size > 0;
}

void AppleBackend::initModule(MachOModule& module, Address imageBase) {
    std::vector<AddressRange> execSections;

    auto header = imageBase.ptr<const mach_header_64>();
    uintptr_t linkeditAddr = 0;
    uintptr_t linkeditFileOff = 0;
    uintptr_t textVMAddr = 0;
    uint32_t dataOff = 0, dataSize = 0;

    auto cmd = reinterpret_cast<const struct load_command*>(header + 1);
    for (uint32_t i = 0; i < header->ncmds; i++) {
        if (cmd->cmd == LC_SEGMENT_64) {
            auto seg = reinterpret_cast<const struct segment_command_64*>(cmd);
            if (strcmp(seg->segname, SEG_LINKEDIT) == 0) {
                linkeditAddr = seg->vmaddr;
                linkeditFileOff = seg->fileoff;
            } else if (strcmp(seg->segname, SEG_TEXT) == 0) {
                textVMAddr = seg->vmaddr;
            }

            auto sects = reinterpret_cast<const struct section_64*>(seg + 1);
            for (uint32_t j = 0; j < seg->nsects; j++) {
                auto& sect = sects[j];
                if (!isCodeSection(sect)) continue;

                execSections.push_back(AddressRange(sect.addr, sect.size));
            }
        } else if (cmd->cmd == LC_FUNCTION_STARTS) {
            auto ldc = reinterpret_cast<const struct linkedit_data_command*>(cmd);
            dataOff = ldc->dataoff;
            dataSize = ldc->datasize;
        }
        cmd = reinterpret_cast<const struct load_command*>((const char*)cmd + cmd->cmdsize);
    }

    for (auto& range : execSections) {
        module.m_executableSections.push_back(RVARange(
            range.low - textVMAddr,
            range.high - textVMAddr
        ));
    }

    std::ranges::sort(module.m_executableSections, {}, &RVARange::low);

    if (!linkeditAddr || !dataOff) return;

    uintptr_t slide = reinterpret_cast<uintptr_t>(header) - textVMAddr;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(linkeditAddr + slide + (dataOff - linkeditFileOff));
    const uint8_t* end = p + dataSize;

    uintptr_t currentOffset = 0;
    while (p < end && *p) {
        uint64_t delta = decodeULEB128(p);
        if (delta == 0) break;
        currentOffset += delta;
        module.m_functionStarts.push_back(currentOffset);
    }
}


}
