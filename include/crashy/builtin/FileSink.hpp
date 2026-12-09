#pragma once
#include <crashy/util/Platform.hpp>
#include <crashy/Extensions.hpp>
#include <asp/fs/Path.hpp>

namespace crashy {

struct FileSinkOptions {
    /// The format for the filename, with ability to use placeholders such as:
    /// - {datetime} - The current date and time in ISO 8601 format
    std::string nameFormat = "{datetime}.log";

    char _reserved_[64]{};
};

class CRASHY_DLL FileSink : public Sink {
public:
    FileSink(asp::fs::Path directory, FileSinkOptions&& options = {});
    ~FileSink();

    void process(CrashReport& report) override;
    int priority() const noexcept override;

    asp::fs::Path const& directory() const;
    asp::fs::Path const& savedReportPath() const;

protected:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}
