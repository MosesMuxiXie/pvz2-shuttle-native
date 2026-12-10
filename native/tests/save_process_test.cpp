// Two game instances can finish different levels at the same time. The save is one
// file, so the commit has to be a transaction across processes: both wins must land,
// a repeated commit must stay single, and a process that dies holding the lock must
// not block the next one forever.

#include "save.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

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

void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

std::string readText(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}

std::size_t occurrences(const std::string& text, const std::string& needle) {
    std::size_t count = 0;
    for (auto at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size())) {
        ++count;
    }
    return count;
}

#ifdef _WIN32
struct Process {
    PROCESS_INFORMATION info{};
};

Process spawn(const fs::path& program, const std::vector<std::string>& arguments) {
    std::wstring command = L'"' + program.wstring() + L'"';
    for (const auto& argument : arguments) {
        command += L" \"" + std::wstring(argument.begin(), argument.end()) + L"\"";
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    Process process;
    if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                        &startup, &process.info)) {
        throw std::runtime_error("cannot start the writer process");
    }
    return process;
}

int wait(Process& process, int milliseconds = 60000) {
    const DWORD result = WaitForSingleObject(process.info.hProcess, static_cast<DWORD>(milliseconds));
    if (result != WAIT_OBJECT_0) {
        TerminateProcess(process.info.hProcess, 99);
        CloseHandle(process.info.hThread);
        CloseHandle(process.info.hProcess);
        throw std::runtime_error("the writer process did not finish in time");
    }
    DWORD code = 0;
    GetExitCodeProcess(process.info.hProcess, &code);
    CloseHandle(process.info.hThread);
    CloseHandle(process.info.hProcess);
    return static_cast<int>(code);
}
#else
// The fixture drives CreateProcessW directly; other hosts keep the test compiling.
struct Process {};

Process spawn(const fs::path&, const std::vector<std::string>&) {
    throw std::runtime_error("the multi-process save fixture needs Windows");
}

int wait(Process&, int = 60000) { return 1; }
#endif

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 3, "usage: save_process_test <fixture dir> <writer exe>");
        const fs::path root = argv[1];
        const fs::path writer = argv[2];
        fs::remove_all(root);
        fs::create_directories(root);
        const fs::path save = root / "profile.json";
        {
            std::ofstream seed(save);
            seed << R"({"version":3,"completed":[],"coins":777})";
        }

        // Two processes, two levels, one file.
        auto first = spawn(writer, {"win", save.string(), "original_sample", "1"});
        auto second = spawn(writer, {"win", save.string(), "original_sample", "2"});
        const int firstCode = wait(first);
        const int secondCode = wait(second);
        require(firstCode == 0 && secondCode == 0,
                "a concurrent commit failed: " + std::to_string(firstCode) + "/" +
                    std::to_string(secondCode) + " " + readText(save.string() + ".error.txt"));

        const auto text = readText(save);
        require(occurrences(text, "\"original_sample:0\"") == 1,
                "the first commit is missing or duplicated: " + text);
        require(occurrences(text, "\"original_sample:1\"") == 1,
                "the second commit is missing or duplicated: " + text);
        require(occurrences(text, "\"coins\"") == 1 && occurrences(text, "777") == 1,
                "a concurrent commit dropped the fields it did not own: " + text);

        // The same win twice is still one win.
        for (int repeat = 0; repeat < 3; ++repeat) {
            auto again = spawn(writer, {"win", save.string(), "original_sample", "1"});
            require(wait(again) == 0, "a repeated commit failed");
        }
        const auto afterRepeat = readText(save);
        require(occurrences(afterRepeat, "\"original_sample:1\"") == 1,
                "a repeated commit duplicated its record: " + afterRepeat);

        // A process that dies holding the lock must not lock the save for good.
        auto dying = spawn(writer, {"crash", save.string()});
        require(wait(dying) == 0, "the crashing writer did not start");
        auto afterCrash = spawn(writer, {"win", save.string(), "original_sample", "3"});
        require(wait(afterCrash) == 0, "the save stayed locked after its holder died");
        require(occurrences(readText(save), "\"original_sample:2\"") == 1,
                "the commit after a crash was lost");

        // A second instance holding the lock makes this one give up and say why.
        SetEnvironmentVariableW(L"PVZ_SAVE_LOCK_WAIT_MS", L"150");
        auto holder = spawn(writer, {"hold", save.string(), "1500"});
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        auto blocked = spawn(writer, {"win", save.string(), "blocked", "1"});
        const int blockedCode = wait(blocked);
        SetEnvironmentVariableW(L"PVZ_SAVE_LOCK_WAIT_MS", nullptr);
        const auto note = readText(save.string() + ".error.txt");
        fs::remove(save.string() + ".error.txt");
        require(blockedCode == 1, "a commit behind a live lock must fail, not block or succeed");
        require(note.find("locked by another process") != std::string::npos,
                "the wait failure must name the lock: " + note);
        require(wait(holder) == 0, "the holder never finished");

#ifdef _WIN32
        // A timed-out save is a failed transaction, not a leaked file handle. The
        // holder is a separate process and writes its marker only after it owns the
        // range, so all twelve failures below are real conflicts rather than races
        // with start-up. Handle counts are the same-process proof: before the lock
        // handle became a value member, each timeout left one open on the lock file.
        const fs::path leakSave = root / "leak.json";
        {
            std::ofstream seed(leakSave);
            seed << R"({"version":3,"completed":[],"coins":5})";
        }
        const fs::path marker = root / "holder.ready";
        auto leakHolder = spawn(writer, {"hold-marked", leakSave.string(), "4000", marker.string()});
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (!fs::exists(marker)) {
            require(std::chrono::steady_clock::now() < deadline,
                    "the lock holder never announced that it owns the range");
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        // The CRT keeps its own copy of the environment for getenv(), so the budget
        // has to be set through both interfaces to apply to this process as well as
        // to any child it starts.
        SetEnvironmentVariableW(L"PVZ_SAVE_LOCK_WAIT_MS", L"0");
        _putenv_s("PVZ_SAVE_LOCK_WAIT_MS", "0");
        DWORD handlesBefore = 0;
        require(GetProcessHandleCount(GetCurrentProcess(), &handlesBefore) != 0,
                "cannot count the handles of this process");
        const auto attemptsStarted = std::chrono::steady_clock::now();
        for (int attempt = 1; attempt <= 12; ++attempt) {
            bool busy = false;
            try {
                shuttle::recordFirstBattleWin(leakSave);
            } catch (const std::exception& error) {
                const std::string message = error.what();
                require(message.find("locked by another process") != std::string::npos &&
                            message.find("kind=busy") != std::string::npos,
                        "a zero-wait conflict must report the holder, not a system error: " + message);
                busy = true;
            }
            require(busy, "a save held by another process accepted a write");
        }
        const auto attemptsElapsed = std::chrono::steady_clock::now() - attemptsStarted;
        DWORD handlesAfter = 0;
        require(GetProcessHandleCount(GetCurrentProcess(), &handlesAfter) != 0,
                "cannot count the handles of this process");
        _putenv_s("PVZ_SAVE_LOCK_WAIT_MS", "");
        SetEnvironmentVariableW(L"PVZ_SAVE_LOCK_WAIT_MS", nullptr);
        require(attemptsElapsed < std::chrono::seconds(3),
                "the zero-wait attempts waited for the holder instead of returning: " +
                    std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(attemptsElapsed)
                                       .count()) +
                    " ms");
        require(handlesAfter == handlesBefore,
                "twelve timed-out waits leaked " + std::to_string(handlesAfter - handlesBefore) +
                    " handles");
        require(wait(leakHolder) == 0, "the marked holder never finished");
        // Same process, after the holder exits: the next save must succeed.
        shuttle::recordFirstBattleWin(leakSave);
        require(occurrences(readText(leakSave), "\"frontyard:0\"") == 1,
                "the save could not be written after its holder released the lock");
#endif

        std::cout << "two processes record both wins, repeats stay single, locks survive a crash\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
