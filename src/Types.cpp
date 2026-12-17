#include <crashy/Types.hpp>
#include <util/debug.hpp>
#include <crashy/util/Assert.hpp>
#include <algorithm>
#include <asp/iter.hpp>

namespace crashy {

static constexpr uint32_t FRAME_FLAG_INLINE = 1 << 0;
static constexpr uint32_t FRAME_FLAG_HIDDEN = 1 << 1;

std::string_view format_as(ExceptionKind kind) {
    switch (kind) {
        case ExceptionKind::AccessViolation: return "Access Violation";
        case ExceptionKind::Breakpoint: return "Breakpoint";
        case ExceptionKind::IllegalInstruction: return "Illegal Instruction";
        case ExceptionKind::FloatingPoint: return "Floating Point Exception";
        case ExceptionKind::StackOverflow: return "Stack Overflow";
        case ExceptionKind::CppException: return "C++ Exception";
        case ExceptionKind::Abort: return "Abort";
        case ExceptionKind::Integer: return "Integer Exception";
        case ExceptionKind::Other: break;
        case ExceptionKind::User: return "User Exception";
    }

    return "Other Exception";
}

std::string_view Image::shortName() const {
    auto lastSlash = name.find_last_of("/\\");
    if (lastSlash == std::string_view::npos) {
        return name;
    }

    return std::string_view{name}.substr(lastSlash + 1);
}

bool Image::contains(Address address) const {
    return address - base < size;
}

RVA Image::relative(Address address) const {
    if (this->contains(address)) {
        return RVA(address - base);
    }

    return 0;
}

RVA StackFrame::imageOffset() const {
    if (image) {
        CRASHY_DEBUG_ASSERT(this->address >= image->base);
        return image->relative(address);
    }
    return 0;
}

static std::string prettyAddress(Address address, const Image* image, bool alwaysShowAbsolute = false) {
    if (!image) {
        // print absolute address
        return fmt::format("0x{:x}", address);
    }

    auto name = image->shortName();
    if (name.empty()) {
        // shouldn't happen in reality
        name = "<unknown>";
        alwaysShowAbsolute = true;
    }

    if (alwaysShowAbsolute) {
        // print absolute (image.dll + 0x1234)
        return fmt::format("0x{:x} ({} + 0x{:x})", address, name, address - image->base);
    } else {
        // print image.dll + 0x1234
        return fmt::format("{} + 0x{:x}", name, address - image->base);
    }
}

std::string StackFrame::toString() const {
    std::string out = prettyAddress(address, image);

    // print symbol in parens
    if (!symbol.empty()) {
        out += fmt::format(" ({} + 0x{:x})", symbol, offset);
    }

    // print debug info
    if (!file.empty()) {
        out += fmt::format(" | {}:{}", file, line);
    }

    // print extended info
    if (!description.empty()) {
        out += fmt::format(" [{}]", description);
    }

    return out;
}

static void applyFlag(uint32_t& flags, uint32_t mask, bool value) {
    if (value) {
        flags |= mask;
    } else {
        flags &= ~mask;
    }
}

static bool getFlag(uint32_t flags, uint32_t mask) {
    return (flags & mask) != 0;
}

void StackFrame::setInline(bool isInline) {
    applyFlag(flags, FRAME_FLAG_INLINE, isInline);
}

bool StackFrame::isInline() const {
    return getFlag(flags, FRAME_FLAG_INLINE);
}

void StackFrame::setHidden(bool isHidden) {
    applyFlag(flags, FRAME_FLAG_HIDDEN, isHidden);
}

bool StackFrame::isHidden() const {
    return getFlag(flags, FRAME_FLAG_HIDDEN);
}

std::string Register::toString() const {
    std::string out = fmt::format("{}: 0x{:x}", name, value);
    if (!description.empty()) {
        out += fmt::format(" [{}]", description);
    }
    return out;
}

void CrashContext::setImages(std::vector<Image> imgs) {
    std::ranges::sort(imgs, std::less{}, &Image::base);
    this->images.set(std::move(imgs));
}

void CrashContext::pushFrame(Address address) {
    this->frames.push_back({
        .address = address,
        .image = this->imageFor(address),
    });
}

void CrashContext::addProcessingError(std::string error) {
    this->processingErrors.push_back(std::move(error));
}

uintptr_t CrashContext::getRegister(RegisterName name) const {
    return asp::iter::from(this->registers)
        .find([&](const Register& reg) {
            return reg.name == name;
        })
        .transform([](const Register& reg) {
            return reg.value;
        })
        .value_or(0);
}

const Image* CrashContext::imageFor(Address address) const {
    auto& images = this->images.getUnchecked();
    auto it = std::ranges::upper_bound(images, address, std::less{}, &Image::base);
    if (it == images.begin()) {
        return nullptr;
    }

    --it;
    if (it->contains(address)) {
        return &*it;
    }

    return nullptr;
}

const Image* CrashContext::imageByName(std::string_view name) const {
    auto& images = this->images.getUnchecked();

    // try exact match first
    auto opt = asp::iter::from(images)
        .find([&](const Image& img) {
            return img.name == name;
        });

    if (opt) return &opt.value().get();

    opt = asp::iter::from(images)
        .find([&](const Image& img) {
            return img.shortName() == name;
        });

    if (opt) return &opt.value().get();
    return nullptr;
}

std::string CrashContext::prettyAddress(Address address, bool show) const {
    auto image = this->imageFor(address);
    return ::crashy::prettyAddress(address, image, show);
}

// Register names

#ifdef CRASHY_ARCH_X64
std::string_view format_as(RegisterName reg) {
    using enum RegisterName;
    switch (reg) {
        case Rax: return "RAX";
        case Rbx: return "RBX";
        case Rcx: return "RCX";
        case Rdx: return "RDX";
        case Rsi: return "RSI";
        case Rdi: return "RDI";
        case Rsp: return "RSP";
        case Rbp: return "RBP";
        case R8: return "R8";
        case R9: return "R9";
        case R10: return "R10";
        case R11: return "R11";
        case R12: return "R12";
        case R13: return "R13";
        case R14: return "R14";
        case R15: return "R15";
        case Rip: return "RIP";
        case Rflags: return "RFLAGS";
    }
    CRASHY_ASSERT(false);
}
#elif defined(CRASHY_ARCH_ARM64)
std::string_view format_as(RegisterName reg) {
    using enum RegisterName;
    switch (reg) {
        case X0: return "X0";
        case X1: return "X1";
        case X2: return "X2";
        case X3: return "X3";
        case X4: return "X4";
        case X5: return "X5";
        case X6: return "X6";
        case X7: return "X7";
        case X8: return "X8";
        case X9: return "X9";
        case X10: return "X10";
        case X11: return "X11";
        case X12: return "X12";
        case X13: return "X13";
        case X14: return "X14";
        case X15: return "X15";
        case X16: return "X16";
        case X17: return "X17";
        case X18: return "X18";
        case X19: return "X19";
        case X20: return "X20";
        case X21: return "X21";
        case X22: return "X22";
        case X23: return "X23";
        case X24: return "X24";
        case X25: return "X25";
        case X26: return "X26";
        case X27: return "X27";
        case X28: return "X28";
        case Fp: return "FP";
        case Lr: return "LR";
        case Sp: return "SP";
        case Pc: return "PC";
        case Cpsr: return "CPSR";
    }
    CRASHY_ASSERT(false);
}
#elif defined(CRASHY_ARCH_ARM)
std::string_view format_as(RegisterName reg) {
    using enum RegisterName;
    switch (reg) {
        case R0: return "R0";
        case R1: return "R1";
        case R2: return "R2";
        case R3: return "R3";
        case R4: return "R4";
        case R5: return "R5";
        case R6: return "R6";
        case R7: return "R7";
        case R8: return "R8";
        case R9: return "R9";
        case R10: return "R10";
        case R11: return "R11";
        case R12: return "R12";
        case Sp: return "SP";
        case Lr: return "LR";
        case Pc: return "PC";
        case Cpsr: return "CPSR";
    }
    CRASHY_ASSERT(false);
}
#endif

}
