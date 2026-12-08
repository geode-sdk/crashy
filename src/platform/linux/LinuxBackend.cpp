#include "LinuxBackend.hpp"
#include <crashy/util/Platform.hpp>
#include <asp/fs.hpp>
#include <util/debug.hpp>
#include <pthread.h>
#include <dlfcn.h>
#include <link.h>
#include <sys/syscall.h>

namespace crashy {

StackBounds LinuxBackend::getCurrentStackBounds() {
    pthread_attr_t attr;
    if (pthread_getattr_np(pthread_self(), &attr) != 0) {
        CRASHY_DEBUG_LOG("pthread_getattr_np failed!");
        return {};
    }

    void* base;
    size_t size;

    bool getStackResult = pthread_attr_getstack(&attr, &base, &size) == 0;
    pthread_attr_destroy(&attr);

    if (!getStackResult) {
        CRASHY_DEBUG_LOG("pthread_attr_getstack failed!");
        return {};
    }

    return StackBounds {
        .low = Address{base},
        .high = Address{(uintptr_t)base + size},
    };
}

Address LinuxBackend::getPC(ucontext_t* context) {
#ifdef CRASHY_ARCH_X64
    return context->uc_mcontext.gregs[REG_RIP];
#elif defined(CRASHY_ARCH_ARM64)
    return context->uc_mcontext.pc;
#elif defined(CRASHY_ARCH_ARM)
    return context->uc_mcontext.arm_pc;
#else
# error Unsupported architecture
#endif
}

Address LinuxBackend::getSP(ucontext_t* context) {
#ifdef CRASHY_ARCH_X64
    return context->uc_mcontext.gregs[REG_RSP];
#elif defined(CRASHY_ARCH_ARM64)
    return context->uc_mcontext.sp;
#elif defined(CRASHY_ARCH_ARM)
    return context->uc_mcontext.arm_sp;
#else
# error Unsupported architecture
#endif
}

void LinuxBackend::captureThreadName(CrashContext& ctx, const RawCrash& rawCrash) {
    auto res = asp::fs::readToString(fmt::format("/proc/self/task/{}/comm", rawCrash.threadId));
    if (!res) {
        debugCheck(res);
    } else {
        ctx.threadName = res.unwrap();
        // this ends with a newline lol
        while (ctx.threadName.ends_with('\n')) {
            ctx.threadName.pop_back();
        }
    }

    if (ctx.threadName.empty()) {
        ctx.threadName = fmt::format("Thread {}", rawCrash.threadId);
    }
}

void LinuxBackend::captureRegisters(CrashContext& ctx, const ucontext_t& context) {
    auto& ss = context.uc_mcontext;
    auto reg = [&](std::string_view name, uintptr_t value) {
        ctx.registers.push_back({
            .name = name,
            .value = value,
        });
    };

#ifdef CRASHY_ARCH_X64
    reg("RAX", ss.gregs[REG_RAX]);
    reg("RBX", ss.gregs[REG_RBX]);
    reg("RCX", ss.gregs[REG_RCX]);
    reg("RDX", ss.gregs[REG_RDX]);
    reg("RSI", ss.gregs[REG_RSI]);
    reg("RDI", ss.gregs[REG_RDI]);
    reg("RSP", ss.gregs[REG_RSP]);
    reg("RBP", ss.gregs[REG_RBP]);
    reg("R8", ss.gregs[REG_R8]);
    reg("R9", ss.gregs[REG_R9]);
    reg("R10", ss.gregs[REG_R10]);
    reg("R11", ss.gregs[REG_R11]);
    reg("R12", ss.gregs[REG_R12]);
    reg("R13", ss.gregs[REG_R13]);
    reg("R14", ss.gregs[REG_R14]);
    reg("R15", ss.gregs[REG_R15]);
    reg("RIP", ss.gregs[REG_RIP]);
#elif defined(CRASHY_ARCH_ARM64)
    reg("X0", ss.regs[0]);
    reg("X1", ss.regs[1]);
    reg("X2", ss.regs[2]);
    reg("X3", ss.regs[3]);
    reg("X4", ss.regs[4]);
    reg("X5", ss.regs[5]);
    reg("X6", ss.regs[6]);
    reg("X7", ss.regs[7]);
    reg("X8", ss.regs[8]);
    reg("X9", ss.regs[9]);
    reg("X10", ss.regs[10]);
    reg("X11", ss.regs[11]);
    reg("X12", ss.regs[12]);
    reg("X13", ss.regs[13]);
    reg("X14", ss.regs[14]);
    reg("X15", ss.regs[15]);
    reg("X16", ss.regs[16]);
    reg("X17", ss.regs[17]);
    reg("X18", ss.regs[18]);
    reg("X19", ss.regs[19]);
    reg("X20", ss.regs[20]);
    reg("X21", ss.regs[21]);
    reg("X22", ss.regs[22]);
    reg("X23", ss.regs[23]);
    reg("X24", ss.regs[24]);
    reg("X25", ss.regs[25]);
    reg("X26", ss.regs[26]);
    reg("X27", ss.regs[27]);
    reg("X28", ss.regs[28]);
    reg("FP", ss.regs[29]);
    reg("LR", ss.regs[30]);
    reg("SP", ss.sp);
    reg("PC", ss.pc);
    reg("CPSR", ss.pstate);
#elif defined(CRASHY_ARCH_ARM)
    reg("R0", ss.arm_r0);
    reg("R1", ss.arm_r1);
    reg("R2", ss.arm_r2);
    reg("R3", ss.arm_r3);
    reg("R4", ss.arm_r4);
    reg("R5", ss.arm_r5);
    reg("R6", ss.arm_r6);
    reg("R7", ss.arm_r7);
    reg("R8", ss.arm_r8);
    reg("R9", ss.arm_r9);
    reg("R10", ss.arm_r10);
    reg("R11", ss.arm_fp);
    reg("R12", ss.arm_ip);
    reg("SP", ss.arm_sp);
    reg("LR", ss.arm_lr);
    reg("PC", ss.arm_pc);
    reg("CPSR", ss.arm_cpsr);
#else
# error Unsupported architecture
#endif
}

void LinuxBackend::captureImages(CrashContext& ctx) {
    std::vector<Image> images;

    dl_iterate_phdr([](dl_phdr_info* info, size_t, void* arg) {
        auto images = (std::vector<Image>*)arg;

        uintptr_t lo = UINTPTR_MAX;
        uintptr_t hi = 0;

        for (int i = 0; i < info->dlpi_phnum; i++) {
            auto& ph = info->dlpi_phdr[i];
            if (ph.p_type != PT_LOAD) {
                continue;
            }

            lo = std::min<uintptr_t>(lo, info->dlpi_addr + ph.p_vaddr);
            hi = std::max<uintptr_t>(hi, info->dlpi_addr + ph.p_vaddr + ph.p_memsz);
        }

        std::string name{info->dlpi_name};
        if (name.empty()) {
            name = asp::fs::readSymlink("/proc/self/exe").unwrapOrDefault().string();
        }

        images->push_back(Image {
            .base = Address{lo},
            .size = hi - lo,
            .name = std::move(name),
        });

        return 0;
    }, &images);

    ctx.setImages(std::move(images));
}

void LinuxBackend::registerCustomSignals(const struct sigaction* sa, struct sigaction* oldSigaction) {
    sigaction(USER_SIGNAL, sa, oldSigaction);
}

ExceptionKind LinuxBackend::signalToExceptionKind(int signal, siginfo_t* info, ucontext_t* context) {
    if (signal == USER_SIGNAL) {
        return ExceptionKind::User;
    }

    return UnixBackend::signalToExceptionKind(signal, info, context);
}

void LinuxBackend::buildRawCrash(RawCrash& crash, int signal, siginfo_t* signalInfo, ucontext_t* context) {
    UnixBackend::buildRawCrash(crash, signal, signalInfo, context);

    // recover our exception pointer
    if (crash.kind == ExceptionKind::User) {
        crash.userExceptionInfo = (UserException*)signalInfo->si_value.sival_ptr;
    }
}

void LinuxBackend::triggerCrash(UserException info) {
    siginfo_t si{};
    si.si_signo = USER_SIGNAL;
    si.si_code = SI_QUEUE;
    si.si_value.sival_ptr = &info;

    // pthread_sigqueue on bionic is available only since api 29+, but the syscall exists for longer than that, so use it
    if (syscall(SYS_rt_tgsigqueueinfo, getpid(), gettid(), USER_SIGNAL, &si) != 0) {
        CRASHY_DEBUG_LOG("Failed to send USER_SIGNAL to self: {}", errno);
    }

    // do a regular abort on failure
    std::abort();
}

#ifndef __ANDROID__
std::unique_ptr<PlatformBackend> createPlatformBackend() {
    return std::make_unique<LinuxBackend>();
}
#endif

}
