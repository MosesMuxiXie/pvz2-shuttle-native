#pragma once

// Environment variables hold file names, and on Windows `getenv()` (and `_dupenv_s`) hand them
// back in the ANSI code page, not UTF-8. A tree under `D:\OneDrive\文档\...` therefore arrives as
// GBK bytes, and both `std::filesystem::path(std::string)` and a UTF-8 re-interpretation of those
// bytes are wrong: the first asks Windows to translate GBK as ANSI (which succeeds by accident),
// the second throws
//     std::system_error: No mapping for the Unicode character exists in the target multi-byte
//     code page.
// `_wgetenv` returns the wide string Windows actually stores, so ask for that instead.
//
// Every `PVZ_*` path variable goes through here. Variables that carry plain text (a date, a flag)
// stay on the narrow readers - their values are ASCII by contract.

#include <cstddef>
#include <cstdlib>
#include <filesystem>

namespace pvz {

/// Directory of the running executable, empty when the platform cannot resolve it.
std::filesystem::path executableDirectory();

/// `PVZ_*` variable as a path, empty when unset or blank. Never throws: a path that cannot be
/// represented is simply absent, and the caller falls through to its next candidate.
inline std::filesystem::path envPath(const char* name) {
    if (name == nullptr || *name == '\0') return {};
#if defined(_WIN32)
    // The names themselves are ASCII (`PVZ_ASSET_ROOT`, ...), so widening them byte by byte is
    // exact; refuse anything longer than this buffer rather than truncating a name silently.
    wchar_t wideName[64] = {};
    std::size_t length = 0;
    for (; name[length] != '\0'; ++length) {
        if (length + 1 >= sizeof(wideName) / sizeof(wideName[0])) return {};
        wideName[length] = static_cast<wchar_t>(static_cast<unsigned char>(name[length]));
    }
    const wchar_t* value = _wgetenv(wideName);
    if (value == nullptr || *value == L'\0') return {};
    return std::filesystem::path(value);
#else
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') return {};
    return std::filesystem::path(value);
#endif
}

}  // namespace pvz
