#include <crashy/Types.hpp>
#include <util/debug.hpp>
#include <algorithm>
#include <asp/iter.hpp>

namespace crashy {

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

Address Image::relative(Address address) const {
    if (this->contains(address)) {
        return address - base;
    }

    return address;
}

RVA StackFrame::imageOffset() const {
    if (image) {
        CRASHY_DEBUG_ASSERT(this->address >= image->base);
        return address - image->base;
    }
    return address;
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

}