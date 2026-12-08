#include "AndroidUnwinder.hpp"

namespace crashy {

uintptr_t AndroidUnwinderContext::getPC() {
    return m_context->unwinder->getPC();
}

uintptr_t AndroidUnwinderContext::getSP() {
    return m_context->unwinder->getSP();
}

std::optional<uintptr_t> AndroidUnwinderContext::readPtr(Address address) {
    return m_context->unwinder->readPtr(address);
}

void AndroidUnwinderContext::setReg(int reg, uintptr_t value) {
    m_context->unwinder->setReg(reg, value);
}

void AndroidUnwinderContext::setPC(uintptr_t value) {
    m_context->unwinder->setPC(value);
}

void AndroidUnwinderContext::setSP(uintptr_t value) {
    m_context->unwinder->setSP(value);
}

}
