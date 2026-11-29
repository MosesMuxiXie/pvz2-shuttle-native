# -*- coding: utf-8 -*-
"""Add the 公告 (news) row to the main menu — idempotent re-run.

The screen itself is `pvz::news::renderNewsHeadless`; the menu is the only place that knows the
screen exists, so it needs an enum value, a name, a row and a branch in `main.cpp`. Ten rows no
longer fit the old geometry (132 + 9*58 + 48 = 702 > 648), so the row height and pitch shrink the
way they did for the 3 -> 9 expansion: 132 + 9*52 + 44 = 644, footer at 648.
"""
import pathlib

ROOT = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\native")
changed, skipped = [], []


def patch(rel, pairs):
    path = ROOT / rel
    text = path.read_text(encoding="utf-8")
    touched = False
    for old, new in pairs:
        if new in text and old not in text:
            continue  # already applied
        assert text.count(old) == 1, f"{rel}: anchor {old[:60]!r} -> {text.count(old)}"
        text = text.replace(old, new)
        touched = True
    if touched:
        path.write_bytes(text.encode("utf-8"))
        changed.append(rel)
    else:
        skipped.append(rel)


patch("src/menu_view.hpp", [
    ("    settings,\n    shop,\n    quit,\n", "    settings,\n    shop,\n    news,\n    quit,\n"),
])

patch("src/menu_view.cpp", [
    (
        '    case MenuChoice::shop: return "shop";\n',
        '    case MenuChoice::shop: return "shop";\n    case MenuChoice::news: return "news";\n',
    ),
    (
        '        {"商店", MenuChoice::shop, true},\n',
        '        {"商店", MenuChoice::shop, true},\n'
        '        {"公告", MenuChoice::news, true},\n',
    ),
    (
        "    // Nine rows: 132 + 8*58 + 48 = 644, clear of the footer at 648. The three-row layout used\n"
        "    // 88 px boxes at 112 px steps; the boxes shrank twice as the meta screens and the shop landed.\n"
        "    constexpr float kItemH = 48.0f;\n"
        "    constexpr float kItemY = 132.0f;\n"
        "    constexpr float kItemStep = 58.0f;\n",
        "    // Ten rows: 132 + 9*52 + 44 = 644, clear of the footer at 648. The three-row layout used\n"
        "    // 88 px boxes at 112 px steps; the boxes shrank three times as the meta screens, the shop\n"
        "    // and the local announcements landed.\n"
        "    constexpr float kItemH = 44.0f;\n"
        "    constexpr float kItemY = 132.0f;\n"
        "    constexpr float kItemStep = 52.0f;\n",
    ),
])

patch("src/main.cpp", [
    (
        "                    } else if (result.choice == pvz::MenuChoice::settings) {\n",
        "                    } else if (result.choice == pvz::MenuChoice::news) {\n"
        "                        // S8-local: the announcements come from `announcements.json`, compiled\n"
        "                        // from CHANGELOG.md. Read-only, no socket, and frames == 0 keeps the\n"
        "                        // screen interactive until Esc.\n"
        "                        const fs::path newsTable = pvz::news::locateAnnouncements(content);\n"
        "                        pvz::news::renderNewsHeadless(newsTable.empty() ? content : newsTable, 0,\n"
        "                                                      {});\n"
        "                    } else if (result.choice == pvz::MenuChoice::settings) {\n",
    ),
])

print("changed:", ", ".join(changed) or "-", "| already applied:", ", ".join(skipped) or "-")
