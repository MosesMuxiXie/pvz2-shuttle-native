// A save has to survive two processes finishing different levels at the same time.
// This writer is the other half of that test: one process, one commit, then exit.
//
// Modes
//   win          <save> <world> <index>   commit a win through the public API
//   hold         <save> <milliseconds>    take the inter-process lock and hold it
//   hold-marked  <save> <ms> <marker>     hold it and announce that the range is owned
//   crash        <save>                   take the lock and die without releasing it

#include "save.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

namespace fs = std::filesystem;

#ifdef _WIN32
struct Handle {
    HANDLE value{INVALID_HANDLE_VALUE};
    Handle() = default;
    explicit Handle(HANDLE handle) : value(handle) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) noexcept : value(other.value) { other.value = INVALID_HANDLE_VALUE; }
    Handle& operator=(Handle&& other) noexcept {
        if (this != &other) {
            if (value != INVALID_HANDLE_VALUE) CloseHandle(value);
            value = other.value;
            other.value = INVALID_HANDLE_VALUE;
        }
        return *this;
    }
    ~Handle() {
        if (value != INVALID_HANDLE_VALUE) CloseHandle(value);
    }
};

// The lock protocol is a sibling file with a one-byte exclusive range. Holding it here
// is exactly what another instance of the game does, so the wait path gets exercised
// without a second copy of save.cpp.
Handle lockInterface(const fs::path& save) {
    fs::path lockPath = save;
    lockPath += ".lock";
    Handle handle{CreateFileW(lockPath.c_str(), GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (handle.value == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("cannot open the lock file");
    }
    OVERLAPPED overlapped{};
    if (!LockFileEx(handle.value, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &overlapped)) {
        throw std::runtime_error("cannot take the save lock");
    }
    return handle;
}
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
struct Handle {
    int value{-1};
    Handle() = default;
    explicit Handle(int descriptor) : value(descriptor) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) noexcept : value(other.value) { other.value = -1; }
    Handle& operator=(Handle&& other) noexcept {
        if (this != &other) {
            if (value >= 0) close(value);
            value = other.value;
            other.value = -1;
        }
        return *this;
    }
    ~Handle() {
        if (value >= 0) close(value);
    }
};
Handle lockInterface(const fs::path& save) {
    fs::path lockPath = save;
    lockPath += ".lock";
    Handle handle{::open(lockPath.c_str(), O_CREAT | O_RDWR, 0666)};
    if (handle.value < 0 || ::flock(handle.value, LOCK_EX) != 0) {
        throw std::runtime_error("cannot take the save lock");
    }
    return handle;
}
#endif

#ifdef _WIN32
std::string utf8(const wchar_t* text) {
    if (text == nullptr) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string out(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    return out;
}
#endif

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        if (argc < 3) {
            std::cerr << "usage: save_process_writer <win|hold|hold-marked|crash> <save> [...]\n";
            return 2;
        }
        const std::string mode = utf8(argv[1]);
        const fs::path save = fs::path(utf8(argv[2]));

        if (mode == "win") {
            if (argc < 5) {
                std::cerr << "win needs a world and a level index\n";
                return 2;
            }
            try {
                shuttle::recordBattleWin(save, utf8(argv[3]), std::stoi(utf8(argv[4])));
            } catch (const std::exception& error) {
                // The parent reads this instead of guessing from an exit code.
                std::ofstream note(save.string() + ".error.txt");
                note << error.what();
                return 1;
            }
            return 0;
        }
        if (mode == "hold") {
            const int milliseconds = argc >= 4 ? std::stoi(utf8(argv[3])) : 1000;
            const auto held = lockInterface(save);
            std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
            return 0;
        }
        if (mode == "hold-marked") {
            // The marker is written only after the range is owned, so the parent's
            // first zero-wait attempt always meets a real holder instead of racing
            // this process's start-up.
            if (argc < 5) {
                std::cerr << "hold-marked needs a duration and a marker path\n";
                return 2;
            }
            const int milliseconds = std::stoi(utf8(argv[3]));
            const auto held = lockInterface(save);
            {
                std::ofstream marker(utf8(argv[4]), std::ios::binary);
                marker << "held";
                marker.flush();
                if (!marker) {
                    std::cerr << "cannot write the hold marker\n";
                    return 3;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
            return 0;
        }
        if (mode == "crash") {
            const auto held = lockInterface(save);
            std::cout.flush();
            std::_Exit(0);
        }
        std::cerr << "unknown mode: " << mode << '\n';
        return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 3;
    }
}
