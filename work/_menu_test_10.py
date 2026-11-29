# -*- coding: utf-8 -*-
"""The menu grew a tenth row (公告), so the render test's row count moves 9 -> 10."""
import pathlib

TEST = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\native\tests\menu_render_test.cpp")
text = TEST.read_text(encoding="utf-8")

old = (
    "        // Nine rows since the meta screens and the shop landed: 继续游戏 / 世界地图 / 图鉴 / 花园 /\n"
    "        // 成就 / 每日挑战 / 设置 / 商店 / 退出. The count is asserted rather than derived from the\n"
    "        // view because a row silently disappearing is exactly the regression this catches.\n"
    "        check(freshResult.items == 9, \"the menu must draw nine items, got \" +\n"
)
new = (
    "        // Ten rows since the meta screens, the shop and the local announcements landed: 继续游戏 /\n"
    "        // 世界地图 / 图鉴 / 花园 / 成就 / 每日挑战 / 设置 / 商店 / 公告 / 退出. The count is asserted\n"
    "        // rather than derived from the view because a row silently disappearing is exactly the\n"
    "        // regression this catches.\n"
    "        check(freshResult.items == 10, \"the menu must draw ten items, got \" +\n"
)
assert text.count(old) == 1, "menu count anchor"
text = text.replace(old, new)
TEST.write_bytes(text.encode("utf-8"))
print("menu_render_test: 9 -> 10")
