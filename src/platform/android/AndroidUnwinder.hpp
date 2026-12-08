#pragma once
#include <unwindstack/Unwinder.h>
#include <unwindstack/Regs.h>
#include <unwindstack/RegsArm64.h>
#include <unwindstack/RegsArm.h>
#include <crashy/Extensions.hpp>
#include <crashy/util/Platform.hpp>
#include <span>

namespace crashy {

static constexpr size_t MAX_STACK_FRAMES = 128;

class AndroidUnwinder;

struct AndroidUnwinderContext::Private {
    AndroidUnwinder* unwinder;
};

class AndroidUnwinder : public unwindstack::Unwinder {
public:
    AndroidUnwinder(
        unwindstack::Maps* maps,
        unwindstack::Regs* regs,
        std::shared_ptr<unwindstack::Memory> process_memory,
        std::span<AndroidUnwindHook* const> hooks
    ) : Unwinder(MAX_STACK_FRAMES, maps, regs, process_memory), m_hooks(hooks) {}

    bool Step(unwindstack::Elf* elf, uint64_t rel_pc, unwindstack::Regs* regs_, unwindstack::Memory* memory, bool* finished, bool* is_signal_frame) override {
        AndroidUnwinderContext::Private p{this};
        AndroidUnwinderContext ctx{&p};

        for (auto hook : m_hooks) {
            if (hook->unwind(ctx)) {
                return true;
            }
        }

        // fallback to elf::step
        return elf->Step(rel_pc, regs_, memory, finished, is_signal_frame);
    }

    uintptr_t getPC() {
        return regs_->pc();
    }

    void setPC(uintptr_t value) {
        regs_->set_pc(value);
    }

    uintptr_t getSP() {
        return regs_->sp();
    }

    void setSP(uintptr_t value) {
        regs_->set_sp(value);
    }

    std::optional<uintptr_t> readPtr(Address address) {
        uintptr_t value;
        if (!process_memory_->ReadFully(address, &value, sizeof(value))) {
            return std::nullopt;
        }

        return value;
    }

    void setReg(int reg, uintptr_t value) {
#ifdef CRASHY_ARCH_ARM64
        auto regs = static_cast<unwindstack::RegsArm64*>(regs_);
#elif defined(CRASHY_ARCH_ARM)
        auto regs = static_cast<unwindstack::RegsArm*>(regs_);
#else
# error Unsupported architecture
#endif

        (*regs)[reg] = value;
    }

private:
    std::span<AndroidUnwindHook* const> m_hooks;
};

}
