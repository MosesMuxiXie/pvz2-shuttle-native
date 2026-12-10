// The packaged client is started by double-clicking it: no arguments, and the
// working directory is whatever the shell was using. These cases pin that the
// content directory is found beside the executable and that a missing tree says
// where it looked instead of starting against half a catalog.
#include "app_paths.hpp"

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void writeFile(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

// A tree that answers the two probes contentCandidates uses.
void makeContentRoot(const fs::path& root) {
    writeFile(root / "plants.json", R"({"id":"sunflower"})");
    fs::create_directories(root / "levels");
    writeFile(root / "levels" / "frontyard_1.json", R"({"id":"frontyard_1"})");
}

void setContentRoot(const fs::path& value) {
#ifdef _WIN32
    _wputenv_s(L"PVZ_CONTENT_ROOT", value.wstring().c_str());
#else
    setenv("PVZ_CONTENT_ROOT", value.string().c_str(), 1);
#endif
}

void clearContentRoot() {
#ifdef _WIN32
    _wputenv_s(L"PVZ_CONTENT_ROOT", L"");
#else
    unsetenv("PVZ_CONTENT_ROOT");
#endif
}

void runBesideExecutable(const fs::path& fixtures) {
    // The launcher lives in a directory whose name has spaces and Chinese text, as
    // an installed copy is likely to.
    const fs::path install = fixtures / u8"程序 files/PvZ 2 SHUTTLE";
    makeContentRoot(install / "content");
    const fs::path executable = install / "PvZ2SHUTTLE.exe";
    writeFile(executable, "stub");

    clearContentRoot();
    const auto resolved = shuttle::findContentRoot(executable);
    require(resolved == install / "content",
            "the packaged tree was not found beside the executable");

    // Starting from another directory must not change the answer.
    const fs::path elsewhere = fixtures / "elsewhere";
    fs::create_directories(elsewhere);
    const auto previous = fs::current_path();
    fs::current_path(elsewhere);
    const auto fromElsewhere = shuttle::findContentRoot(executable);
    fs::current_path(previous);
    require(fromElsewhere == install / "content",
            "the content lookup depended on the working directory");

    // A portable copy that ships the tree without the extra directory level.
    const fs::path portable = fixtures / u8"便携拷贝/portable";
    makeContentRoot(portable);
    writeFile(portable / "PvZ2SHUTTLE.exe", "stub");
    require(shuttle::findContentRoot(portable / "PvZ2SHUTTLE.exe") == portable,
            "a portable copy that keeps content beside the exe was not found");
}

void runEnvironmentOverride(const fs::path& fixtures) {
    const fs::path install = fixtures / "override/install";
    fs::create_directories(install);
    writeFile(install / "PvZ2SHUTTLE.exe", "stub");
    const fs::path data = fixtures / u8"override/数据包";
    makeContentRoot(data);

    setContentRoot(data);
    const auto resolved = shuttle::findContentRoot(install / "PvZ2SHUTTLE.exe");
    clearContentRoot();
    require(resolved == data, "PVZ_CONTENT_ROOT did not win over the packaged tree");

    // With the override gone and nothing beside the exe, the failure names every
    // place it looked instead of inventing a path.
    try {
        static_cast<void>(shuttle::findContentRoot(install / "PvZ2SHUTTLE.exe"));
        throw std::runtime_error("a missing content tree was accepted");
    } catch (const std::runtime_error& error) {
        const std::string text = error.what();
        require(text.find("no content directory found") != std::string::npos,
                "the failure did not name the missing content directory");
        require(text.find("looked in") != std::string::npos,
                "the failure did not list the candidate directories");
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "usage: app_paths_test <fixtures>");
        const fs::path fixtures = fs::path(argv[1]);
        fs::remove_all(fixtures);
        fs::create_directories(fixtures);

        runBesideExecutable(fixtures);
        runEnvironmentOverride(fixtures);
        std::cout << "app_paths=beside-exe,override,portable\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
