#include <crashy/builtin/macos/AtosSymbolizer.hpp>
#include <util/debug.hpp>
#include <asp/iter.hpp>
#include <charconv>
#include <unistd.h>
#include <spawn.h>
#include <fcntl.h>

extern char** environ;

namespace crashy {

struct AtosEntry {
    Address address;
    std::string symbol;
    uint32_t offset = 0;
    std::string file;
    uint32_t line = 0;
};

struct AtosSymbolizer::Impl {
    bool m_initialized = false;
    std::vector<AtosEntry> m_entries;
};

AtosSymbolizer::AtosSymbolizer() : m_impl(std::make_unique<Impl>()) {}

AtosSymbolizer::~AtosSymbolizer() = default;

static std::string executeCommand(const char* cmd) {
    std::string out;

    int fds[2];
    if (pipe(fds) != 0) return "";

    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
    if (fds[0] > STDERR_FILENO) {
        posix_spawn_file_actions_addclose(&actions, fds[0]);
    }
    if (fds[1] > STDERR_FILENO) {
        posix_spawn_file_actions_addclose(&actions, fds[1]);
    }

    const char* argv[] = {
        "/bin/sh",
        "-c",
        cmd,
        nullptr
    };

    pid_t pid;
    int rc = posix_spawn(&pid, "/bin/sh", &actions, nullptr, (char* const*)argv, environ);
    posix_spawn_file_actions_destroy(&actions);

    // close write end
    close(fds[1]);
    if (rc != 0) {
        close(fds[0]);
        return {};
    }

    std::array<char, 4096> buf;
    while (true) {
        auto n = read(fds[0], buf.data(), buf.size());
        if (n > 0) {
            out.append(buf.data(), n);
        } else if (n == 0 || errno != EINTR) {
            break;
        }
    }
    close(fds[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
        // wait for child to exit
    }

    return out;
}

static uint32_t parseNum(std::string_view str, int base = 10) {
    uint32_t out;

    auto begin = str.data();
    auto end = str.data() + str.size();
    auto result = std::from_chars(begin, end, out, base);
    if (result.ec != std::errc() || result.ptr != end) {
        return 0;
    }

    return out;
}

static std::string_view trim(std::string_view str) {
    while (str.starts_with(' ') || str.starts_with('\t')) {
        str.remove_prefix(1);
    }
    while (str.ends_with(' ') || str.ends_with('\t')) {
        str.remove_suffix(1);
    }
    return str;
}

void AtosSymbolizer::initialize(CrashContext& ctx) {
    m_impl->m_initialized = true;

    if (ctx.frames.empty()) {
        return;
    }

    std::string command = fmt::format("/usr/bin/atos --fullPath -p {} ", getpid());
    for (auto& frame : ctx.frames) {
        command += fmt::format("{} ", frame.address);
    }

    auto output = executeCommand(command.c_str());
    m_impl->m_entries = asp::iter::lines(output)
        .filterMap([](std::string_view line) -> std::optional<std::string_view> {
            auto trimmed = trim(line);
            if (trimmed.empty()) {
                return std::nullopt;
            }
            return trimmed;
        })
        .enumerate()
        .take(ctx.frames.size())
        .filterMap([&](auto pair) -> std::optional<AtosEntry> {
            auto [idx, line] = pair;
            // The format of the line is as follows, one of the options below:
            // symbolname (in image.dylib) (file.cpp:10)
            // symbolname (in image.dylib) + 0x5678
            // symbolname (in image.dylib)
            // 0x12345678 (in image.dylib)
            // 0x12345678

            // check if it was entirely unresolved
            auto inPos = line.find(" (in ");
            if (inPos == std::string_view::npos) {
                return std::nullopt;
            }

            auto imageEnd = line.find(')', inPos + 5);
            if (imageEnd == std::string_view::npos) {
                return std::nullopt;
            }

            AtosEntry entry{};
            entry.address = ctx.frames[idx].address;

            auto symbolOrAddress = trim(line.substr(0, inPos));
            if (symbolOrAddress.starts_with("0x")) {
                return std::nullopt;
            }

            // otherwise, we got a symbol
            entry.symbol = symbolOrAddress;

            // check for symbol offset
            auto suffix = trim(line.substr(imageEnd + 1));

            if (suffix.starts_with('+')) {
                entry.offset = parseNum(trim(suffix.substr(1)));
            } else if (suffix.starts_with('(') && suffix.ends_with(')')) {
                auto colon = suffix.rfind(':');
                if (colon != std::string_view::npos) {
                    entry.file = trim(suffix.substr(1, colon - 1));
                    auto lineStr = trim(suffix.substr(colon + 1, suffix.size() - colon - 2));
                    entry.line = parseNum(lineStr);
                }
            }

            return entry;
        })
        .collect();
}

bool AtosSymbolizer::symbolize(CrashContext& ctx, StackFrame& frame) noexcept {
    if (!m_impl->m_initialized) {
        try {
            this->initialize(ctx);
        } catch (const std::exception& e) {
            CRASHY_DEBUG_LOG("AtosSymbolizer failed to initialize: {}", e.what());
            return false;
        }
    }

    auto atosEntry = asp::iter::from(m_impl->m_entries)
        .find([&](const AtosEntry& entry) {
            return entry.address == frame.address;
        });

    if (!atosEntry) {
        return false;
    }

    auto& entry = atosEntry->get();
    frame.symbol = entry.symbol;
    frame.offset = entry.offset;
    frame.file = entry.file;
    frame.line = entry.line;

    return true;
}

int AtosSymbolizer::priority() const noexcept {
    return 400; // less priority than builtin, more than dladdr
}

}
