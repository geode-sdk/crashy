#include <crashy/builtin/FileSink.hpp>
#include <crashy/Report.hpp>
#include <util/debug.hpp>
#include <asp/fs.hpp>

using namespace asp::fs;

namespace crashy {

struct FileSink::Impl {
    asp::fs::Path m_directory;
    asp::fs::Path m_savedReportPath;
    FileSinkOptions m_options;

    Impl(asp::fs::Path directory, FileSinkOptions options)
        : m_directory(std::move(directory)), m_options(std::move(options)) {}
};

FileSink::FileSink(Path directory, FileSinkOptions&& options)
    : m_impl(std::make_unique<Impl>(std::move(directory), std::move(options))) {}

FileSink::~FileSink() = default;

void FileSink::process(CrashReport& report) {
    crashy::debugCheck(asp::fs::createDirAll(m_impl->m_directory));

    auto now = asp::SystemTime::now();

    auto name = fmt::format(fmt::runtime(m_impl->m_options.nameFormat),
        fmt::arg("datetime", now.format("{:%Y-%m-%d %H-%M-%S}.{:03}"))
    );
    m_impl->m_savedReportPath = m_impl->m_directory / name;

    crashy::debugCheck(asp::fs::write(m_impl->m_savedReportPath, report.toString()));
}

asp::fs::Path const& FileSink::savedReportPath() const {
    return m_impl->m_savedReportPath;
}

asp::fs::Path const& FileSink::directory() const {
    return m_impl->m_directory;
}

int FileSink::priority() const noexcept {
    return Priority::Highest;
}

}
