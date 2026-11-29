# -*- coding: utf-8 -*-
"""Route every PVZ_* path variable through pvz::envPath (wide on Windows).

Why: `getenv()` / `_dupenv_s()` return the ANSI code page on Windows, so a tree under
`D:\\OneDrive\\文档\\...` arrives as GBK bytes and `fs::path(std::string)` (or a UTF-8
re-interpretation) throws
    std::system_error: No mapping for the Unicode character exists in the target multi-byte code page.
The new header `native/src/env_path.hpp` asks `_wgetenv` instead.
"""
import pathlib

SRC = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\native\src")

edits = []


def patch(name, pairs, include_after=None, include_line='#include "env_path.hpp"'):
    path = SRC / name
    text = path.read_text(encoding="utf-8")
    for old, new in pairs:
        assert text.count(old) == 1, f"{name}: anchor {old[:60]!r} count {text.count(old)}"
        text = text.replace(old, new)
    if include_line not in text:
        assert include_after is not None, f"{name}: need include anchor"
        assert text.count(include_after) >= 1, f"{name}: include anchor missing"
        text = text.replace(include_after, include_after + "\n" + include_line, 1)
    path.write_bytes(text.encode("utf-8"))
    edits.append(name)


# 1. news.cpp: fromEnv delegates.
patch(
    "news.cpp",
    [(
        'fs::path fromEnv(const char* name) {\n'
        '    const std::string raw = environmentValue(name);\n'
        '    if (raw.empty()) return fs::path();\n'
        '    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(raw.data()), raw.size()));\n'
        '}\n',
        'fs::path fromEnv(const char* name) {\n'
        '    // Wide reader: `environmentValue()` above is the narrow one and would hand back ANSI\n'
        '    // bytes for a tree whose path contains non-ASCII characters (see `env_path.hpp`).\n'
        '    return ::pvz::envPath(name);\n'
        '}\n',
    )],
    include_after='#include "news.hpp"',
)

# 2. shop_view.cpp
patch(
    "shop_view.cpp",
    [(
        '    if (const char* configured = std::getenv("PVZ_ASSET_ROOT")) {\n'
        '        if (configured[0] != \'\\0\') return std::filesystem::path(configured);\n'
        '    }\n',
        '    if (const std::filesystem::path configured = pvz::envPath("PVZ_ASSET_ROOT");\n'
        '        !configured.empty()) {\n'
        '        return configured;\n'
        '    }\n',
    )],
    include_after='#include "shop_view.hpp"',
)

# 3. almanac_view.cpp: two sites.
patch(
    "almanac_view.cpp",
    [(
        '    if (const char* configured = std::getenv("PVZ_GENERATED_DIR")) {\n'
        '        if (configured[0] != \'\\0\') {\n'
        '            std::error_code error;\n'
        '            const std::filesystem::path candidate =\n'
        '                std::filesystem::path(configured) / "metagame.json";\n'
        '            if (std::filesystem::is_regular_file(candidate, error)) return candidate;\n'
        '        }\n'
        '    }\n',
        '    if (const std::filesystem::path configured = pvz::envPath("PVZ_GENERATED_DIR");\n'
        '        !configured.empty()) {\n'
        '        std::error_code error;\n'
        '        const std::filesystem::path candidate = configured / "metagame.json";\n'
        '        if (std::filesystem::is_regular_file(candidate, error)) return candidate;\n'
        '    }\n',
    ), (
        '    if (const char* configured = std::getenv("PVZ_ASSET_ROOT")) {\n'
        '        if (configured[0] != \'\\0\') return std::filesystem::path(configured);\n'
        '    }\n',
        '    if (const std::filesystem::path configured = pvz::envPath("PVZ_ASSET_ROOT");\n'
        '        !configured.empty()) {\n'
        '        return configured;\n'
        '    }\n',
    )],
    include_after='#include "almanac_view.hpp"',
)

# 4. loc.cpp
patch(
    "loc.cpp",
    [(
        '    const std::string configured = readVariable("PVZ_GENERATED_DIR");\n'
        '    if (!configured.empty()) {\n'
        '        out.emplace_back(fs::path(configured) / kFileName);\n'
        '    }\n',
        '    if (const fs::path configured = pvz::envPath("PVZ_GENERATED_DIR"); !configured.empty()) {\n'
        '        out.emplace_back(configured / kFileName);\n'
        '    }\n',
    )],
    include_after='#include "loc.hpp"',
)

print("patched:", ", ".join(edits))
