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

    void setPrelude(std::string text);
    void addSection(int order, std::string title, std::string body);
    void setMetadata(std::string key, std::string value);

    void setDegraded(bool degraded);
    void setMinimal(bool minimal);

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