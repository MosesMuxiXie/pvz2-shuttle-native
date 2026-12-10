#include "app_paths.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <system_error>

namespace shuttle {
namespace {

bool looksLikeContentRoot(const std::filesystem::path& candidate) {
    std::error_code error;
    // The registries sit at the top of the content root beside the levels tree.
    if (!std::filesystem::is_regular_file(candidate / "plants.json", error)) {
        return false;
    }
    return std::filesystem::is_directory(candidate / "levels", error);
}

std::filesystem::path environmentRoot() {
#ifdef _WIN32
    wchar_t* value = nullptr;
    std::size_t length = 0;
    if (_wdupenv_s(&value, &length, L"PVZ_CONTENT_ROOT") != 0 || value == nullptr) {
        return {};
    }
    const std::filesystem::path root(value);
    std::free(value);
    return root;
#else
    const char* value = std::getenv("PVZ_CONTENT_ROOT");
    if (value == nullptr || *value == '\0') {
        return {};
    }
    return std::filesystem::path(value);
#endif
}

std::filesystem::path baseDirectory(std::filesystem::path executable) {
    std::error_code error;
    if (executable.empty()) {
        return std::filesystem::current_path(error);
    }
    if (std::filesystem::is_directory(executable, error)) {
        return executable;
    }
    return executable.parent_path();
}

}  // namespace

std::vector<std::filesystem::path> contentCandidates(const std::filesystem::path& executable) {
    std::vector<std::filesystem::path> roots;
    if (const auto override = environmentRoot(); !override.empty()) {
        roots.push_back(override);
    }
    const auto base = baseDirectory(executable);
    roots.push_back(base / "content");
    // A portable copy may ship the tree without the extra directory level.
    roots.push_back(base);
    return roots;
}

std::filesystem::path findContentRoot(const std::filesystem::path& executable) {
    const auto roots = contentCandidates(executable);
    for (const auto& root : roots) {
        if (looksLikeContentRoot(root)) {
            return root;
        }
    }
    std::string message = "no content directory found for " + baseDirectory(executable).string();
    for (const auto& root : roots) {
        message += "\n  looked in " + root.string();
    }
    throw std::runtime_error(message);
}

}  // namespace shuttle
