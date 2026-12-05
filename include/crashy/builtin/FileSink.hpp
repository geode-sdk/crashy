#pragma once
#include <crashy/Extensions.hpp>
#include <asp/fs/Path.hpp>

namespace crashy {

struct FileSinkOptions {
    /// The format for the filename, with ability to use placeholders such as:
    /// - {datetime} - The current date and time in ISO 8601 format
    std::string nameFormat = "{datetime}.log";
};

class FileSink : public Sink {
public:
    FileSink(asp::fs::Path directory, FileSinkOptions options = {});

    void process(CrashReport& report) noexcept override;
    int priority() const noexcept override;

    asp::fs::Path const& savedReportPath() const;

protected:
    asp::fs::Path m_directory;
    asp::fs::Path m_savedReportPath;
    FileSinkOptions m_options;
};

}
