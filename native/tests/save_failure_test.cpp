#include "save.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

namespace {

// Both failure classes come from the same Win32 code, so the error text has to
// say which one happened. That is what lets a caller tell "the game is running
// twice" from "this file is not mine to replace".
std::string replaceFailure(const std::filesystem::path& path, const std::string& world, int index) {
    try {
        shuttle::recordBattleWin(path, world, index);
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

bool has(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 2, "Expected isolated fixture directory");
        const auto root = std::filesystem::path(argv[1]);
        std::filesystem::create_directories(root);
        const std::string original = R"({"version":3,"completed":[],"coins":777})";

        // Files whose replacement actually succeeded; the retention check only looks
        // at these, so a platform branch never inspects a file it did not write.
        std::vector<std::filesystem::path> replaced;
        const auto locked = root / "locked.json";
        { std::ofstream output(locked); output << original; }
#ifdef _WIN32
        struct Handle { HANDLE value; ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); } };
        {
            // A reader without delete sharing makes the replacement wait, then fail.
            Handle reader{CreateFileW(locked.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr)};
            require(reader.value != INVALID_HANDLE_VALUE, "Cannot create controlled non-delete-sharing reader");
            const auto failure = replaceFailure(locked, "frontyard", 1);
            require(!failure.empty(), "Locked replacement did not report a failure");
            require(has(failure, "win32=") && has(failure, "staged="),
                    "Replacement failure lost the Win32 code or staged source path");
            require(has(failure, "kind=sharing"), "A held handle must be reported as a sharing failure");
            // The error code alone cannot name the holder, so the message must carry
            // the target and the restart-manager answer (even when it reports none).
            require(has(failure, "target=") && has(failure, "holders="),
                    "A sharing failure must name its target and ask who holds it");
            require(!has(failure, "attempts=1,"), "A held handle must be retried before giving up");
        }

        // The same Win32 code, but no number of retries can win this one.
        const auto readOnly = root / "readonly.json";
        { std::ofstream output(readOnly); output << original; }
        require(SetFileAttributesW(readOnly.c_str(), FILE_ATTRIBUTE_READONLY) != 0,
                "Cannot mark the fixture read-only");
        const auto permission = replaceFailure(readOnly, "frontyard", 1);
        require(has(permission, "kind=permission"),
                "A read-only destination must be reported as a permission failure");
        require(has(permission, "attempts=1,"), "A permission failure must not be retried");

        // A failed replacement must leave the previous save readable and unchanged, and a
        // retry once the cause is gone must record the win exactly once.
        const auto before = [&] {
            std::ifstream input(readOnly);
            return std::string{std::istreambuf_iterator<char>(input), {}};
        }();
        const auto failed = replaceFailure(readOnly, "cowboy", 7);
        require(has(failed, "kind=permission"), "A read-only save must fail as a permission error");
        const auto survived = [&] {
            std::ifstream input(readOnly);
            return std::string{std::istreambuf_iterator<char>(input), {}};
        }();
        require(survived == before, "A failed replacement rewrote the save it could not replace");
        require(!has(survived, "cowboy:6"), "A failed replacement left a record behind");
        SetFileAttributesW(readOnly.c_str(), FILE_ATTRIBUTE_NORMAL);
        require(replaceFailure(readOnly, "cowboy", 7).empty(), "The retry after a permission failure must succeed");
        require(replaceFailure(readOnly, "cowboy", 7).empty(), "A repeated retry must stay successful");
        const auto retried = [&] {
            std::ifstream input(readOnly);
            return std::string{std::istreambuf_iterator<char>(input), {}};
        }();
        const auto count = [](const std::string& text, const std::string& needle) {
            std::size_t total = 0;
            for (auto at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size())) {
                ++total;
            }
            return total;
        };
        require(count(retried, "\"cowboy:6\"") == 1, "A retried success must record the win exactly once");
        SetFileAttributesW(readOnly.c_str(), FILE_ATTRIBUTE_NORMAL);
        const auto afterClear = replaceFailure(readOnly, "frontyard", 1);
        require(afterClear.empty(), "Clearing the read-only bit must let the replacement through");
        // Releasing the reader must also unblock the first file.
        const auto afterRelease = replaceFailure(locked, "frontyard", 1);
        require(afterRelease.empty(), "Releasing the reader must let the replacement through");
        replaced.push_back(locked);
        replaced.push_back(readOnly);
#else
        // No Win32 sharing model here: prove the portable path writes its own file.
        const auto portableFile = root / "portable.json";
        shuttle::recordBattleWin(portableFile, "cowboy", 6);
        replaced.push_back(portableFile);
#endif

        for (const auto& path : replaced) {
            std::ifstream input(path);
            const std::string retained{std::istreambuf_iterator<char>(input), {}};
            require(retained.find("\"frontyard:0\"") != std::string::npos ||
                        retained.find("\"cowboy:5\"") != std::string::npos,
                    "A successful replacement lost the recorded win");
            require(has(retained, "\"coins\"") && has(retained, "777"),
                    "Replacement dropped the unknown fields it did not own");
        }
        const auto untouched = root / "untouched.json";
        { std::ofstream output(untouched); output << original; }
        const auto untouchedFailure = replaceFailure(untouched / "child", "frontyard", 1);
        require(!untouchedFailure.empty(), "A destination below a file must fail with a diagnostic");

        std::cout << "sharing waits, permission stops, originals survive\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
