#include "save.hpp"

#include <vector>

#include "catalog.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <mutex>
#include <random>
#include <stdexcept>
#include <system_error>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <RestartManager.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace shuttle {
namespace {
// Windows reports a sharing violation without saying who holds the file. The restart
// manager answers exactly that question for a path, so a real failure can name the
// process instead of only its error code. It is a diagnostic: the retry policy and the
// public behaviour stay unchanged.
#ifdef _WIN32
std::wstring holder_names(const std::filesystem::path& destination) {
    DWORD session = 0;
    if (RmStartSession(&session, 0, nullptr) != ERROR_SUCCESS) return {};
    const auto close = [&session] { RmEndSession(session); };
    const std::wstring path = destination.wstring();
    const wchar_t* resources[] = {path.c_str()};
    if (RmRegisterResources(session, 1, resources, 0, nullptr, 0, nullptr) != ERROR_SUCCESS) {
        close();
        return {};
    }
    UINT needed = 0, count = 0;
    DWORD reason = RmRebootReasonNone;
    if (RmGetList(session, &needed, &count, nullptr, &reason) != ERROR_MORE_DATA || needed == 0) {
        close();
        return {};
    }
    std::vector<RM_PROCESS_INFO> processes(needed);
    if (RmGetList(session, &needed, &count, processes.data(), &reason) != ERROR_SUCCESS) {
        close();
        return {};
    }
    std::wstring names;
    for (UINT index = 0; index < count; ++index) {
        if (!names.empty()) names += L", ";
        names += processes[index].strAppName;
    }
    close();
    return names;
}
#endif
}  // namespace

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

#ifdef _WIN32
// Set PVZ_SAVE_TRACE to a file path to append what the publish step observed. It is
// diagnostic only: no branch reads it, and an unset variable costs one getenv call.
void traceSave(const std::string& line) {
    const char* path = std::getenv("PVZ_SAVE_TRACE");
    if (path == nullptr || *path == '\0') {
        return;
    }
    std::ofstream out(std::filesystem::u8path(path), std::ios::app | std::ios::binary);
    out << line << '\n';
}

std::string describeTarget(const fs::path& destination) {
    std::error_code error;
    const bool exists = fs::exists(destination, error);
    const auto attributes = GetFileAttributesW(destination.c_str());
    std::string target = "exists=" + std::to_string(exists ? 1 : 0) +
                         " attrs=" + std::to_string(attributes == INVALID_FILE_ATTRIBUTES ? 0 : attributes);
    HANDLE probe = CreateFileW(destination.c_str(), GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (probe == INVALID_HANDLE_VALUE) {
        target += " open_all=" + std::to_string(GetLastError());
    } else {
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(probe, &info)) {
            target += " links=" + std::to_string(info.nNumberOfLinks) +
                      " bytes=" + std::to_string((static_cast<unsigned long long>(info.nFileSizeHigh) << 32) |
                                                 info.nFileSizeLow);
        }
        CloseHandle(probe);
    }
    return target;
}

// MoveFileExW answers access denied for two very different situations: a handle
// that was opened without delete sharing, and a destination the caller may not
// rewrite at all. Only the first one is worth waiting for, so probe the file
// before spending the retry budget.
enum class ReplaceFailure { sharing, permission, other };

ReplaceFailure classify(DWORD code, const fs::path& destination) {
    if (code == ERROR_SHARING_VIOLATION || code == ERROR_LOCK_VIOLATION) {
        return ReplaceFailure::sharing;
    }
    if (code != ERROR_ACCESS_DENIED) {
        return ReplaceFailure::other;
    }
    // A read-only destination refuses write access; a file that somebody else
    // holds refuses sharing. Both surface from MoveFileExW as access denied.
    HANDLE probe = CreateFileW(destination.c_str(), GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (probe == INVALID_HANDLE_VALUE) {
        const auto probeCode = GetLastError();
        if (probeCode == ERROR_FILE_NOT_FOUND || probeCode == ERROR_PATH_NOT_FOUND ||
            probeCode == ERROR_SHARING_VIOLATION || probeCode == ERROR_LOCK_VIOLATION) {
            // The file vanished or is still held: the next attempt can win.
            return ReplaceFailure::sharing;
        }
        return ReplaceFailure::permission;
    }
    CloseHandle(probe);
    // The bytes are writable, so the writer was only mid-close; try again shortly.
    return ReplaceFailure::sharing;
}

const char* describe(ReplaceFailure failure) {
    switch (failure) {
    case ReplaceFailure::sharing: return "sharing";
    case ReplaceFailure::permission: return "permission";
    case ReplaceFailure::other: return "other";
    }
    return "other";
}
#endif

// Reading must never deny a later replace: MSVC's std::ifstream asks for
// FILE_SHARE_READ | FILE_SHARE_WRITE only, so a close still in flight makes
// MoveFileExW answer access denied. Every read here shares delete as well.
std::string readFileBytes(const fs::path& path) {
#ifdef _WIN32
    HANDLE input = CreateFileW(path.c_str(), GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (input == INVALID_HANDLE_VALUE) {
        throw std::system_error(GetLastError(), std::system_category(), "cannot open save");
    }
    struct Closer {
        HANDLE handle;
        ~Closer() { CloseHandle(handle); }
    } closer{input};
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(input, &size) || size.QuadPart < 0 || size.QuadPart > 64 * 1024 * 1024) {
        throw std::runtime_error("cannot size save");
    }
    std::string text(static_cast<std::size_t>(size.QuadPart), '\0');
    std::size_t offset = 0;
    while (offset < text.size()) {
        DWORD read = 0;
        const auto want = static_cast<DWORD>(std::min<std::size_t>(text.size() - offset, 1 << 20));
        if (!ReadFile(input, text.data() + offset, want, &read, nullptr)) {
            throw std::system_error(GetLastError(), std::system_category(), "cannot read save");
        }
        if (read == 0) {
            throw std::runtime_error("save ended early");
        }
        offset += read;
    }
    return text;
#else
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open save");
    }
    std::ostringstream bytes;
    bytes << input.rdbuf();
    return bytes.str();
#endif
}

json parseSaveText(const std::string& text) {
    auto data = json::parse(text);
    if (!data.is_object()) {
        throw std::runtime_error("save must be a JSON object");
    }
    if (const auto version = data.find("version"); version != data.end() &&
        (!version->is_number_integer() || (*version != 2 && *version != 3))) {
        throw std::runtime_error("unsupported save version");
    }
    if (const auto completed = data.find("completed"); completed != data.end() && !completed->is_null() &&
        (!completed->is_array() || !std::ranges::all_of(*completed, &json::is_string))) {
        throw std::runtime_error("completed levels must be an array of strings");
    }
    return data;
}

// When a rename cannot replace the target at all, the bytes are still writable:
// measured on this host, delete disposition and GENERIC_WRITE both succeed while
// MoveFileExW keeps answering 5. Rewrite the existing file under a backup, then
// drop the backup; readSave restores it if the process dies mid-write.
bool overwriteInPlace(const fs::path& destination, const fs::path& source) {
    std::error_code error;
    if (!fs::exists(destination, error)) {
        return false;
    }
    std::string bytes;
    try {
        bytes = readFileBytes(source);
    } catch (const std::exception&) {
        return false;
    }
    auto backup = destination;
    backup += ".bak";
    if (!fs::copy_file(destination, backup, fs::copy_options::overwrite_existing, error) || error) {
        traceSave("inplace-backup failed " + error.message());
        return false;
    }
    HANDLE output = CreateFileW(destination.c_str(), GENERIC_WRITE | GENERIC_READ,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) {
        traceSave("inplace-open win32=" + std::to_string(GetLastError()));
        fs::remove(backup, error);
        return false;
    }
    LARGE_INTEGER zero{};
    SetFilePointerEx(output, zero, nullptr, FILE_BEGIN);
    std::size_t offset = 0;
    bool ok = true;
    while (ok && offset < bytes.size()) {
        DWORD written = 0;
        const auto want = static_cast<DWORD>(std::min<std::size_t>(bytes.size() - offset, 1 << 20));
        if (!WriteFile(output, bytes.data() + offset, want, &written, nullptr) || written == 0) {
            ok = false;
            break;
        }
        offset += written;
    }
    if (ok && !SetEndOfFile(output)) ok = false;
    if (ok && !FlushFileBuffers(output)) ok = false;
    CloseHandle(output);
    if (!ok) {
        std::error_code restore;
        fs::copy_file(backup, destination, fs::copy_options::overwrite_existing, restore);
        traceSave("inplace-write failed win32=" + std::to_string(GetLastError()));
        return false;
    }
    fs::remove(backup, error);
    traceSave("inplace ok bytes=" + std::to_string(bytes.size()));
    return true;
}

// Publishing a save replaces whatever was already there. std::filesystem::rename
// refuses an existing target on Windows, and concurrent writers can briefly hold
// the old file open, so retry the transient sharing errors before giving up.
// Waiting never fixes a denied ACL, so that case fails on the first attempt and
// reports the difference instead of burning the caller's time.
void replaceFile(const fs::path& source, const fs::path& destination) {
#ifdef _WIN32
    // A scanner or backup agent can hold a just-written file for well over a second.
// The in-process writers are already serialised by recordBattleWin's mutex, so a
// sharing failure here means the handle is external; wait it out, then report.
constexpr int maxSharingAttempts = 600;
    for (int attempt = 1;; ++attempt) {
        if (MoveFileExW(source.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            if (attempt > 1) {
                traceSave("replace recovered attempts=" + std::to_string(attempt));
            }
            return;
        }
        const auto code = GetLastError();
        // A rename can stay refused while the file itself is writable. After a
        // short attempt window, rewrite in place instead of burning the whole budget.
        const bool forced = std::getenv("PVZ_SAVE_FORCE_INPLACE") != nullptr;
        if ((forced && attempt == 1) || attempt == 12 || attempt == 60) {
            if (overwriteInPlace(destination, source)) {
                return;
            }
        }
        const auto failure = classify(code, destination);
        if (attempt <= 20 || attempt % 100 == 0) {
            traceSave("replace attempt=" + std::to_string(attempt) + " win32=" + std::to_string(code) +
                      " kind=" + describe(failure) + " " + describeTarget(destination));
        }
        if (failure != ReplaceFailure::sharing || attempt >= maxSharingAttempts) {
            std::string message = "cannot replace save (win32=" + std::to_string(code) +
                                  ", kind=" + describe(failure) +
                                  ", attempts=" + std::to_string(attempt) +
                                  ", target=" + utf8Path(destination) +
                                  ", staged=" + utf8Path(source) + ")";
            if (failure == ReplaceFailure::sharing) {
                // A sharing failure names no holder in its error code. Ask the restart
                // manager, so the report says which process kept the file open.
                const auto holders = holder_names(destination);
                message += holders.empty() ? std::string(", holders=none reported")
                                           : ", holders=" + utf8Path(std::filesystem::path(holders));
            }
            throw std::system_error(static_cast<int>(code), std::system_category(), message);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
#else
    fs::rename(source, destination);
#endif
}

// The operating-system object behind the lock, owned by a value member. A
// SaveLock that throws while waiting is never fully constructed, so its own
// destructor does not run; the member destructor still does, which is what makes
// a timed-out wait release the handle. The previous version opened the file and
// closed it only in ~SaveLock, so every timeout leaked one handle.
class LockHandle {
public:
    LockHandle() = default;
    LockHandle(const LockHandle&) = delete;
    LockHandle& operator=(const LockHandle&) = delete;

    ~LockHandle() { reset(); }

#ifdef _WIN32
    HANDLE get() const { return handle_; }
    bool valid() const { return handle_ != INVALID_HANDLE_VALUE; }
    void reset(HANDLE handle = INVALID_HANDLE_VALUE) {
        if (handle_ != INVALID_HANDLE_VALUE) {
            OVERLAPPED overlapped{};
            UnlockFileEx(handle_, 0, 1, 0, &overlapped);
            CloseHandle(handle_);
        }
        handle_ = handle;
    }

private:
    HANDLE handle_{INVALID_HANDLE_VALUE};
#else
    int get() const { return descriptor_; }
    bool valid() const { return descriptor_ >= 0; }
    void reset(int descriptor = -1) {
        if (descriptor_ >= 0) {
            ::flock(descriptor_, LOCK_UN);
            ::close(descriptor_);
        }
        descriptor_ = descriptor;
    }

private:
    int descriptor_{-1};
#endif
};

// A save is shared state with any other running copy of the game. The mutex inside
// recordBattleWin only serialises threads, so two processes still read the same file,
// merge their own win and publish: last writer wins and the other edit disappears.
// The lock is a sibling file with a one-byte exclusive range. The operating system
// releases it when the holder exits, so a crash cannot leave a save locked for good.
class SaveLock {
public:
    explicit SaveLock(const fs::path& destination) : path_(destination) {
        path_ += ".lock";
        std::error_code error;
        const auto parent = path_.has_parent_path() ? path_.parent_path() : fs::path(".");
        if (!fs::exists(parent, error)) {
            fs::create_directories(parent, error);
        }
        open();
        // On a timeout the exception unwinds through this constructor, so the
        // LockHandle member closes the file before the caller sees the error.
        wait();
    }

    SaveLock(const SaveLock&) = delete;
    SaveLock& operator=(const SaveLock&) = delete;

private:
    enum class Attempt { acquired, busy, failed };

    // A second instance normally finishes in milliseconds; the budget only decides how
    // long to wait before reporting. The fixture shortens it to prove the report.
    static int budgetMilliseconds() {
        if (const char* value = std::getenv("PVZ_SAVE_LOCK_WAIT_MS"); value != nullptr) {
            try {
                return std::max(0, std::stoi(value));
            } catch (const std::exception&) {
                return 0;
            }
        }
        return 30000;
    }

    void open() {
#ifdef _WIN32
        const HANDLE handle = CreateFileW(path_.c_str(), GENERIC_READ | GENERIC_WRITE,
                                          FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                          nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        const DWORD code = handle == INVALID_HANDLE_VALUE ? GetLastError() : ERROR_SUCCESS;
        handle_.reset(handle);
        if (!handle_.valid()) {
            throw std::system_error(static_cast<int>(code), std::system_category(),
                                    utf8Path(path_) + ": cannot open the save lock (win32=" +
                                        std::to_string(code) + ", kind=system)");
        }
#else
        handle_.reset(::open(path_.c_str(), O_CREAT | O_RDWR, 0666));
        if (!handle_.valid()) {
            const int code = errno;
            throw std::system_error(code, std::system_category(),
                                    utf8Path(path_) + ": cannot open the save lock (errno=" +
                                        std::to_string(code) + ", kind=system)");
        }
#endif
    }

    // A held range and a broken lock are different answers: only the first one
    // deserves the retry budget, and only the second one means the caller cannot
    // save no matter how long it waits.
    Attempt tryLock(unsigned long& code) {
#ifdef _WIN32
        OVERLAPPED overlapped{};
        if (LockFileEx(handle_.get(), LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0,
                       &overlapped) != 0) {
            return Attempt::acquired;
        }
        code = GetLastError();
        return code == ERROR_LOCK_VIOLATION || code == ERROR_SHARING_VIOLATION ? Attempt::busy
                                                                              : Attempt::failed;
#else
        if (::flock(handle_.get(), LOCK_EX | LOCK_NB) == 0) {
            return Attempt::acquired;
        }
        code = static_cast<unsigned long>(errno);
        return errno == EWOULDBLOCK || errno == EAGAIN ? Attempt::busy : Attempt::failed;
#endif
    }

    void wait() {
        const int budget = budgetMilliseconds();
        const auto started = std::chrono::steady_clock::now();
        for (;;) {
            unsigned long code = 0;
            const auto attempt = tryLock(code);
            if (attempt == Attempt::acquired) return;
            if (attempt == Attempt::failed) {
#ifdef _WIN32
                throw std::system_error(static_cast<int>(code), std::system_category(),
                                        utf8Path(path_) + ": cannot lock the save (win32=" +
                                            std::to_string(code) + ", kind=system)");
#else
                throw std::system_error(static_cast<int>(code), std::system_category(),
                                        utf8Path(path_) + ": cannot lock the save (errno=" +
                                            std::to_string(code) + ", kind=system)");
#endif
            }
            // A zero budget still takes one attempt, then reports the holder, which
            // is what the handle-leak fixture relies on.
            if (std::chrono::steady_clock::now() - started >= std::chrono::milliseconds(budget)) {
                throw std::runtime_error(utf8Path(path_) +
                                         ": the save is locked by another process (kind=busy, waited " +
                                         std::to_string(budget) + " ms)");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    fs::path path_;
    LockHandle handle_;
};

json readSave(const fs::path& path) {
    try {
        return parseSaveText(readFileBytes(path));
    } catch (const std::exception& error) {
        // A crash between the in-place rewrite and its backup cleanup leaves the
        // previous generation beside the save. It is only used when the live file
        // cannot be parsed.
        auto backup = path;
        backup += ".bak";
        std::error_code ignored;
        if (fs::exists(backup, ignored)) {
            try {
                auto data = parseSaveText(readFileBytes(backup));
                fs::copy_file(backup, path, fs::copy_options::overwrite_existing, ignored);
                fs::remove(backup, ignored);
#ifdef _WIN32
                traceSave("read recovered from backup path=" + utf8Path(path));
#endif
                return data;
            } catch (const std::exception&) {
            }
        }
        throw std::runtime_error(utf8Path(path) + ": " + error.what());
    }
}

class StagedSave {
public:
    explicit StagedSave(const fs::path& parent) {
        fs::create_directories(parent);
        std::random_device random;
        for (int attempt = 0; attempt < 8; ++attempt) {
            auto candidate = parent / (".shuttle-save-" + std::to_string(random()));
            if (fs::create_directory(candidate)) {
                directory_ = std::move(candidate);
                return;
            }
        }
        throw std::runtime_error("cannot create a temporary save directory");
    }

    StagedSave(const StagedSave&) = delete;
    StagedSave& operator=(const StagedSave&) = delete;

    ~StagedSave() {
        std::error_code error;
        fs::remove(path(), error);
        fs::remove(directory_, error);
    }

    fs::path path() const { return directory_ / "save.json"; }

private:
    fs::path directory_;
};

bool writeSave(const fs::path& destination, const json& data, bool replace) {
    // Every in-process writer stages a file and then renames it over the same
    // destination. Two renames that overlap leave the loser looking at a
    // delete-pending target: Windows reports ERROR_ACCESS_DENIED with no holder,
    // because the old file is still waiting for the winner's handles to close.
    // Serialising the publish step removes that self-inflicted race; a handle from
    // outside this process is still reported as sharing and waited out below.
    static std::mutex publish;
    const std::lock_guard lock(publish);
    try {
        const auto parent = destination.has_parent_path() ? destination.parent_path() : fs::path(".");
        const StagedSave staged(parent);
        std::ofstream output;
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output.open(staged.path(), std::ios::binary);
        output << data.dump(2) << '\n';
        output.close();
#ifdef _WIN32
        traceSave("publish destination=" + utf8Path(destination) + " replace=" + (replace ? "1" : "0") +
                  " staged=" + utf8Path(staged.path()));
#endif
        if (replace) {
            replaceFile(staged.path(), destination);
        } else {
            std::error_code error;
            fs::create_hard_link(staged.path(), destination, error);
            if (error == std::errc::file_exists) {
                return false;
            }
            if (error) {
                throw std::system_error(error, "cannot publish save");
            }
        }
        return true;
    } catch (const std::exception& error) {
        throw std::runtime_error(utf8Path(destination) + ": " + error.what());
    }
}

}

void importPythonSave(const std::filesystem::path& source, const std::filesystem::path& destination) {
    const SaveLock transaction(destination);
    if (!writeSave(destination, readSave(source), false)) {
        throw std::runtime_error(utf8Path(destination) + ": destination save already exists");
    }
}

void recordBattleWin(const std::filesystem::path& path, const std::string& world, int oneBasedLevelIndex) {
    if (world.empty()) {
        throw std::runtime_error("A win needs its world name");
    }
    if (oneBasedLevelIndex < 1) {
        throw std::runtime_error("Level indexes start at 1");
    }
    const auto key = world + ":" + std::to_string(oneBasedLevelIndex - 1);
    // Two threads may finish different levels at once; the read-modify-write
    // below would otherwise drop one of the wins. Cross-process writers still
    // resolve last-writer-wins, which keeps a single corrupt file out of reach.
    static std::mutex guard;
    const std::lock_guard lock(guard);
    // Held across the read, the merge and the publish: that whole span is the transaction.
    const SaveLock transaction(path);
    if (!fs::exists(path)) {
        const json fresh = {{"version", 3}, {"completed", json::array({key})}};
        if (writeSave(path, fresh, false)) {
            return;
        }
    }
    auto data = readSave(path);
    auto& completed = data["completed"];
    if (completed.is_null()) {
        completed = json::array();
    }
    if (std::ranges::find(completed, json(key)) == completed.end()) {
        completed.push_back(key);
        writeSave(path, data, true);
    }
}

void recordFirstBattleWin(const std::filesystem::path& path) {
    recordBattleWin(path, "frontyard", 1);
}

}
