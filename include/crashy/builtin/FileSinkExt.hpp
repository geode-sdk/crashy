#pragma once
#include "FileSink.hpp"

namespace crashy {

struct FileSinkExtOptions : FileSinkOptions {
    char _reserved_[64]{};
};

/// More feature-rich version of FileSink. Besides just saving the report as a file in the given directory, it offers the following features:
/// * Saving an ephemeral 'last-crashed' file indicator, which can be used to detect if the previous launch crashed
class CRASHY_DLL FileSinkExt : public FileSink {
public:
    FileSinkExt(asp::fs::Path directory, FileSinkExtOptions&& options = {});
    ~FileSinkExt();

    void process(CrashReport& report) override;

    /// Returns whether the last launch of the program ended in a crash, detected via a 'last-crashed' indicator file.
    /// This is initialized once during sink creation, where the file is deleted.
    /// Every call to this function will return `true` for the entire runtime of the program, if a crash was detected.
    bool getLastCrashed() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}
