#pragma once
#include <crashy/util/Address.hpp>
#include <Geode/Result.hpp>
#include <asp/fs/Path.hpp>
#include <asp/sync/Mutex.hpp>
#include <atomic>
#include <optional>
#include <semaphore>
#include <Windows.h>

namespace crashy {

struct DbgHelpSymbol {
    std::string name;
    uintptr_t offset;
    std::string file;
    uint32_t line;
};

/// Lazy-init dbghelp session for symbolication, thread-safe
class DbgHelpSession {
public:
    DbgHelpSession() = default;
    ~DbgHelpSession();
    DbgHelpSession(const DbgHelpSession&) = delete;
    DbgHelpSession& operator=(const DbgHelpSession&) = delete;

    /// Eagerly initializes the dbghelp session, returning Ok() if already initialized.
    geode::Result<> init();

    /// Adds a symbol path, has no effect if already initialized
    void addSymbolPath(asp::fs::Path path);

    /// Look up the given absolute address and try to resolve a symbol
    std::optional<DbgHelpSymbol> lookup(Address address);

private:
    enum class State {
        Idle,
        Initializing,
        Initialized,
        Failed,
    };

    std::atomic<State> m_state{State::Idle};
    std::counting_semaphore<> m_semaphore{0};
    std::optional<std::string> m_error;
    HANDLE m_process;
    asp::Mutex<std::vector<asp::fs::Path>> m_symbolPaths;

    geode::Result<> doInit();
};

}
