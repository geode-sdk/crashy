#include <crashy/Report.hpp>
#include <algorithm>
#include <fmt/format.h>

namespace crashy {

struct ReportData {
    std::string prelude;
    std::vector<ReportSection> sections;
    std::vector<std::pair<std::string, std::string>> metadata;
    bool degraded = false;
    bool minimal = false;

    void sortSections() {
        std::ranges::stable_sort(sections, std::less{}, &ReportSection::order);
    }
};

class ReportBuilder::Impl {
public:
    CrashContext& ctx;
    ReportData data;

    Impl(CrashContext& ctx) : ctx(ctx) {}
};

class CrashReport::Impl {
public:
    CrashContext& ctx;
    ReportData data;
    std::string stringified;

    Impl(ReportBuilder::Impl&& builder) : ctx(builder.ctx), data(std::move(builder.data)) {}
};

ReportBuilder::ReportBuilder(CrashContext& ctx) : m_impl(std::make_unique<Impl>(ctx)) {}

ReportBuilder::~ReportBuilder() = default;

void ReportBuilder::setPrelude(std::string text) {
    m_impl->data.prelude = std::move(text);
}

void ReportBuilder::addSection(int order, std::string title, std::string body) {
    m_impl->data.sections.push_back({order, std::move(title), std::move(body)});
}

void ReportBuilder::setMetadata(std::string key, std::string value) {
    m_impl->data.metadata.push_back({std::move(key), std::move(value)});
}

void ReportBuilder::setDegraded(bool degraded) {
    m_impl->data.degraded = degraded;
}

void ReportBuilder::setMinimal(bool minimal) {
    m_impl->data.minimal = minimal;
}

void ReportBuilder::removeSection(std::string_view title) {
    std::erase_if(m_impl->data.sections, [&](const ReportSection& section) {
        return section.title == title;
    });
}

CrashContext& ReportBuilder::context() {
    return m_impl->ctx;
}

CrashReport ReportBuilder::build() && {
    m_impl->data.sortSections();

    return CrashReport(std::make_unique<CrashReport::Impl>(std::move(*m_impl)));
}

// Crash report

CrashReport::CrashReport(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

CrashReport::~CrashReport() = default;
CrashReport::CrashReport(CrashReport&&) noexcept = default;
CrashReport& CrashReport::operator=(CrashReport&&) noexcept = default;

/// Structured access to raw crash report data
const CrashContext& CrashReport::context() const {
    return m_impl->ctx;
}

std::span<const StackFrame> CrashReport::frames() const {
    return m_impl->ctx.frames;
}

std::span<const Image> CrashReport::images() const {
    return m_impl->ctx.images.getUnchecked();
}

std::span<const Register> CrashReport::registers() const {
    return m_impl->ctx.registers;
}

const ExceptionInfo& CrashReport::exception() const {
    return m_impl->ctx.exception;
}

/// Presentation
std::span<const ReportSection> CrashReport::sections() const {
    return m_impl->data.sections;
}

std::span<const std::pair<std::string, std::string>> CrashReport::metadata() const {
    return m_impl->data.metadata;
}


std::string_view CrashReport::toString() const {
    if (m_impl->stringified.empty()) {
        m_impl->stringified = this->stringify();
    }

    return m_impl->stringified;
}

std::string CrashReport::stringify() const {
    std::string out;

    if (!m_impl->data.prelude.empty()) {
        out += m_impl->data.prelude;
        out += '\n';
    }

    if (m_impl->data.minimal) {
        out += "WARNING: Another crash was encountered while handling the first crash, so the report is in minimal mode. The information below relates to the second crash that happened.\n";
    } else if (m_impl->data.degraded) {
        out += "WARNING: The crash report is considered degraded because of failures during the handling of this crash. It may contain incomplete data.\n";
    }
    if (m_impl->data.degraded || m_impl->data.minimal) {
        out += '\n';
    }

    for (auto& section : m_impl->data.sections) {
        out += fmt::format("=== {} ===\n", section.title);
        out += section.body;
        out += '\n';
    }

    // TODO: metadata?

    return out;
}

bool CrashReport::degraded() const {
    return m_impl->data.degraded;
}

bool CrashReport::minimal() const {
    return m_impl->data.minimal;
}

}
