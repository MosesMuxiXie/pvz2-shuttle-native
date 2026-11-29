# -*- coding: utf-8 -*-
"""`art_index.cpp` is the sixth env read that bypassed the wide reader.

With `PVZ_ASSET_ROOT=D:\\OneDrive\\文档\\...` the narrow `getenv()` hands back GBK bytes, so
`fs::path(override_)` resolves to a name that does not exist and the menu reports
`ui/font_zh.ttc: cannot open the Chinese font`.
"""
import pathlib

SRC = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\native\src")
path = SRC / "art_index.cpp"
text = path.read_text(encoding="utf-8")

old = (
    '    // 1) an explicit override wins and is used as the asset directory itself\n'
    '    if (const char* override_ = std::getenv("PVZ_ASSET_ROOT"); override_ != nullptr && *override_ != \'\\0\')\n'
    '        candidates.emplace_back(override_);\n'
)
new = (
    '    // 1) an explicit override wins and is used as the asset directory itself. The wide reader\n'
    '    // matters: `getenv()` returns ANSI bytes on Windows, so a tree under a non-ASCII path would\n'
    '    // otherwise be looked up under a mangled name (see `env_path.hpp`).\n'
    '    if (const std::filesystem::path override_ = pvz::envPath("PVZ_ASSET_ROOT");\n'
    '        !override_.empty())\n'
    '        candidates.emplace_back(override_);\n'
)
assert text.count(old) == 1, "art_index env anchor"
text = text.replace(old, new)

if '#include "env_path.hpp"' not in text:
    anchor = '#include "art_index.hpp"\n'
    assert anchor in text, "include anchor"
    text = text.replace(anchor, anchor + '#include "env_path.hpp"\n', 1)

path.write_bytes(text.encode("utf-8"))
print("art_index.cpp: PVZ_ASSET_ROOT via envPath")
