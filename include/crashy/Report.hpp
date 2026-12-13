#pragma once
#include <string>
#include <memory>
#include <span>
#include <utility>
#include "Types.hpp"

namespace crashy {

struct ReportSection {
    int order = 0;
    std::string title;
    std::string body;
};

namespace SectionOrder {
    inline constexpr int AppInfo = 100;
    inline constexpr int Exception = 200;
    inline constexpr int Stack = 300;
    inline constexpr int Registers = 400;
    inline constexpr int Disassembly = 450;
    inline constexpr int CaptureErrors = 500;
    inline constexpr int OriginalCrash = 600;
    inline constexpr int Images = 1000;
}

class CrashReport;

class CRASHY_DLL ReportBuilder {
public:
    ReportBuilder(CrashContext& ctx);
    ~ReportBuilder();

    /// Sets the content for the prelude section of the report.
    /// This is text that appears at the very top of the report, without any header or separator, before all sections.
    /// The default crash handler sets this to a timestamp and a brief message about the crash.
    void setPrelude(std::string text);

    /// Adds a new section to the report. Sections are rendered using the `order` parameter.
    /// Order does not have to be unique, and sections with the same order will be rendered in the order they were added.
    ///
    /// Example:
    /// ```cpp
    /// builder.addSection(3, "Section 1", "First section\nMultiline body");
    /// builder.addSection(1, "Section 2", "Second section");
    /// builder.addSection(2, "Section 3", "Third section");
    /// ```
    ///
    /// will produce the following report:
    /// ```
    /// === Section 2 ===
    /// Second section
    ///
    /// === Section 3 ===
    /// Third section
    ///
    /// == Section 1 ===
    /// First section
    /// Multiline body
    /// ```
    void addSection(int order, std::string title, std::string body);

    /// Sets a key-value pair for metadata of the report.
    /// Currently, this isn't rendered and only accessible when the report is build via `CrashReport`.
    void setMetadata(std::string key, std::string value);

    /// Set to `true` if significant errors happened during processing the crash report.
    /// Prefer not setting this manually, instead call `CrashContext::addProcessingError`
    void setDegraded(bool degraded);
    /// Set to `true` when the crash report is generated in "minimal" mode, with little extra processing.
    /// Must not be set manually, set by internal crashy code.
    void setMinimal(bool minimal);

    /// Removes all sections with the given title from the report
    void removeSection(std::string_view title);

    CrashContext& context();

    /// Builds a crash report once everything has been run
    CrashReport build() &&;

private:
    friend class CrashReport;
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

class CRASHY_DLL CrashReport {
public:
    ~CrashReport();

    CrashReport(const CrashReport&) = delete;
    CrashReport& operator=(const CrashReport&) = delete;
    CrashReport(CrashReport&&) noexcept;
    CrashReport& operator=(CrashReport&&) noexcept;

    /// Structured access to raw crash report data
    const CrashContext& context() const;
    std::span<const StackFrame> frames() const;
    std::span<const Image> images() const;
    std::span<const Register> registers() const;
    const ExceptionInfo& exception() const;

    /// Presentation
    std::span<const ReportSection> sections() const;
    std::span<const std::pair<std::string, std::string>> metadata() const;

    /// Renders and caches the report to a human-readable crashlog
    std::string_view toString() const;

    /// Returns if some work was skipped due to failures
    bool degraded() const;
    /// Returns if the produced report is a report made in the "minimal" report mode.
    /// Minimal mode is activated when a crash handler runs into a fault, as a result
    /// of a bug in crashy or in one of the custom providers.
    ///
    /// Minimal mode runs as little custom code as possible, so the crash report will be missing information.
    bool minimal() const;

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;

    friend class ReportBuilder;
    friend class CrashHandler;

    CrashReport(std::unique_ptr<Impl> impl);

    std::string stringify() const;
};

}