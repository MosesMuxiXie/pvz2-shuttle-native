# -*- coding: utf-8 -*-
"""Register the tenth screenshot scene: the local announcements screen (S8-local).

Nine scenes became ten when `--news` landed. The scene list is data, so the entry is one tuple plus
its note; the tool's `--check` then renders it like the rest.
"""
import pathlib

TOOL = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\tools\snapshot_baseline.py")
text = TOOL.read_text(encoding="utf-8")

old = (
    '    "settings": (\n'
    '        ["--settings", "content", "--assets", ASSETS, "--frames", "3"],\n'
    '        "设置页；音量滑块的默认值来自存档，空存档走默认",\n'
    '    ),\n'
    '}\n'
)
new = (
    '    "settings": (\n'
    '        ["--settings", "content", "--assets", ASSETS, "--frames", "3"],\n'
    '        "设置页；音量滑块的默认值来自存档，空存档走默认",\n'
    '    ),\n'
    '    "news": (\n'
    '        ["--news", "native/generated", "--assets", ASSETS, "--frames", "3"],\n'
    '        "公告页（S8-local）：条目来自 CHANGELOG.md 编译的 announcements.json，零网络",\n'
    '    ),\n'
    '}\n'
)
assert text.count(old) == 1, f"scenes anchor -> {text.count(old)}"
text = text.replace(old, new)

# The docstring counts the scenes; keep it honest.
text = text.replace(
    "#: scene -> (argv after the executable, note). The snapshot path is appended by `argv_with_out`,\n"
    "#: never baked in here: eight scenes take it as the value of `--snapshot`, while `--battle-snapshot`",
    "#: scene -> (argv after the executable, note). The snapshot path is appended by `argv_with_out`,\n"
    "#: never baked in here: nine scenes take it as the value of `--snapshot`, while `--battle-snapshot`",
)

TOOL.write_bytes(text.encode("utf-8"))
print("snapshot_baseline.py: scenes 9 -> 10 (news)")
