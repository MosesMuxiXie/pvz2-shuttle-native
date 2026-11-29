# -*- coding: utf-8 -*-
"""`--menu` resolved its asset tree with a two-candidate cwd search, so the launcher's own checkout
layout (`<workspace>/PvZ2SHUTTLE/assets`) was invisible unless the process was started from the
workspace root. Every other screen already goes through `pvz::locateAssetRoot`, which honours
`PVZ_ASSET_ROOT` (wide read), the executable directory and an upward walk. Use the same one.
"""
import pathlib

MAIN = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\native\src\main.cpp")
text = MAIN.read_text(encoding="utf-8")

old = (
    "            if (assetRoot.empty()) {\n"
    "                // Same discovery the other screens use, so a checkout needs no --assets.\n"
    "                for (const fs::path& candidate :\n"
    "                     {fs::current_path() / \"PvZ2SHUTTLE\" / \"assets\", fs::current_path() / \"assets\"}) {\n"
    "                    if (fs::is_regular_file(candidate / \"ui/font_zh.ttc\")) {\n"
    "                        assetRoot = candidate;\n"
    "                        break;\n"
    "                    }\n"
    "                }\n"
    "            }\n"
)
new = (
    "            if (assetRoot.empty())\n"
    "                // Same discovery the other screens use: PVZ_ASSET_ROOT (wide read), the\n"
    "                // executable's own directory, then an upward walk, so a checkout needs no\n"
    "                // --assets no matter which directory the shell started in.\n"
    "                assetRoot = pvz::locateAssetRoot(content);\n"
)
assert text.count(old) == 1, f"menu assetRoot anchor -> {text.count(old)}"
text = text.replace(old, new)
MAIN.write_bytes(text.encode("utf-8"))
print("main.cpp: --menu asset root via locateAssetRoot")
