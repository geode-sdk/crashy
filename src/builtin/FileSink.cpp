#include <crashy/builtin/FileSink.hpp>
#include <crashy/Report.hpp>
#include <util/debug.hpp>
#include <asp/fs.hpp>

using namespace asp::fs;

namespace crashy {

FileSink::FileSink(Path directory, FileSinkOptions options)
    : m_directory(std::move(directory)), m_options(std::move(options)) {}

void FileSink::process(CrashReport& report) noexcept {
    crashy::debugCheck(asp::fs::createDirAll(m_directory));

    auto now = asp::SystemTime::now();

    auto name = fmt::format(fmt::runtime(m_options.nameFormat),
        fmt::arg("datetime", now.format("{:%Y-%m-%d %H-%M-%S}.{:03}"))
    );
    m_savedReportPath = m_directory / name;

    crashy::debugCheck(asp::fs::write(m_savedReportPath, report.toString()));
}

asp::fs::Path const& FileSink::savedReportPath() const {
    return m_savedReportPath;
}

int FileSink::priority() const noexcept {
    return Priority::Highest;
}

}
