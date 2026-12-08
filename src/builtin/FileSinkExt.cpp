#include <crashy/builtin/FileSinkExt.hpp>
#include <util/debug.hpp>
#include <asp/fs.hpp>

namespace crashy {

struct FileSinkExt::Impl {
    bool m_lastCrashed = false;
};

FileSinkExt::FileSinkExt(asp::fs::Path directory, FileSinkExtOptions&& options)
    : FileSink(std::move(directory), std::move(options)), m_impl(std::make_unique<Impl>())
{
    auto lastCrashedFile = this->directory() / "last-crashed";
    if (lastCrashedFile.exists()) {
        m_impl->m_lastCrashed = true;
        (void) asp::fs::remove(lastCrashedFile);
    }
}

FileSinkExt::~FileSinkExt() = default;

void FileSinkExt::process(CrashReport& report) {
    FileSink::process(report);

    auto lastCrashedFile = this->directory() / "last-crashed";
    crashy::debugCheck(asp::fs::write(lastCrashedFile, ""));
}

bool FileSinkExt::getLastCrashed() const {
    return m_impl->m_lastCrashed;
}

}