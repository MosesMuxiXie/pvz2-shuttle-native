# -*- coding: utf-8 -*-
"""Wire --news and --daily --date into the CLI.

Three edits, all inside native/src/main.cpp:
  1. help text: add the --news line and --date on --daily;
  2. the six-screen dispatch condition grows to seven (--news);
  3. the option loop learns --date, and the dispatch grows the --news branch.
"""
import pathlib

REPO = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc")
MAIN = REPO / "native" / "src" / "main.cpp"

text = MAIN.read_text(encoding="utf-8")
original = text

# ---------------------------------------------------------------- 1. help text
old_help = ('"[--frames <n>]\\n  --daily <content directory> [--metagame <json>] [--page <n>] "\n'
            '                         "[--assets <dir>] [--snapshot <out.png>] [--frames <n>]\\n  '
            '--rewards-report <content directory> "')
new_help = ('"[--frames <n>]\\n  --daily <content directory> [--metagame <json>] [--page <n>] "\n'
            '                         "[--date <YYYY-MM-DD>] [--assets <dir>] [--snapshot <out.png>] "\n'
            '                         "[--frames <n>]\\n  --news <content directory> [--assets <dir>] "\n'
            '                         "[--snapshot <out.png>] [--frames <n>]\\n  '
            '--rewards-report <content directory> "')
assert text.count(old_help) == 1, "help anchor"
text = text.replace(old_help, new_help)

# ------------------------------------------------------- 2. dispatch condition
old_cond = ('        if (args.size() >= 3 && (args[1] == "--almanac" || args[1] == "--garden" ||\n'
            '                                 args[1] == "--achievements" || args[1] == "--daily" ||\n'
            '                                 args[1] == "--settings" || args[1] == "--shop-screen")) {\n'
            '            // The six meta screens, same contract as every other screen command: one flag, one\n')
new_cond = ('        if (args.size() >= 3 && (args[1] == "--almanac" || args[1] == "--garden" ||\n'
            '                                 args[1] == "--achievements" || args[1] == "--daily" ||\n'
            '                                 args[1] == "--settings" || args[1] == "--shop-screen" ||\n'
            '                                 args[1] == "--news")) {\n'
            '            // The seven meta screens, same contract as every other screen command: one flag, one\n')
assert text.count(old_cond) == 1, "condition anchor"
text = text.replace(old_cond, new_cond)

# ------------------------------------------------------------ 3a. --date option
old_meta_opt = ('                } else if (flag == "--metagame") {\n'
                '                    metagame = value("--metagame");\n')
new_meta_opt = ('                } else if (flag == "--metagame") {\n'
                '                    metagame = value("--metagame");\n'
                '                } else if (flag == "--date" && screen == "--daily") {\n'
                '                    // S8-local: the calendar day the daily rows are judged against. Without\n'
                '                    // it the screen uses today, which makes a screenshot unreproducible.\n'
                '                    date = pvz::pathUtf8(value("--date"));\n')
assert text.count(old_meta_opt) == 1, "metagame option anchor"
text = text.replace(old_meta_opt, new_meta_opt)

# declare the local
old_decl = '            int page = 0;\n            int frames = 0;\n'
new_decl = '            int page = 0;\n            int frames = 0;\n            std::string date;\n'
assert text.count(old_decl) == 1, "decl anchor"
text = text.replace(old_decl, new_decl)

# --------------------------------------------------------------- 3b. --date wired
old_daily = ('                options.frames = frames;\n'
             '                options.page = page;\n'
             '                out = pvz::meta::renderDailyHeadless(model, options);\n')
new_daily = ('                options.frames = frames;\n'
             '                options.page = page;\n'
             '                options.date = date;\n'
             '                out = pvz::meta::renderDailyHeadless(model, options);\n')
assert text.count(old_daily) == 1, "daily options anchor"
text = text.replace(old_daily, new_daily)

# ------------------------------------------------------------- 3c. --news branch
old_else = ('            } else {\n'
            '                // Settings: the screen applies the values to the process-wide mixer itself; this\n')
new_else = ('            } else if (screen == "--news") {\n'
            '                // S8-local: the announcements and the version line are read from\n'
            '                // `announcements.json` (`CHANGELOG.md` headings + the compiled-in version).\n'
            '                // Nothing here opens a socket, and a missing table is an answer, not a throw.\n'
            '                out = pvz::news::renderNewsHeadless(content, frames, snapshot);\n'
            '            } else {\n'
            '                // Settings: the screen applies the values to the process-wide mixer itself; this\n')
assert text.count(old_else) == 1, "else anchor"
text = text.replace(old_else, new_else)

# ------------------------------------------------------------------- include
old_inc = '#include "shop_view.hpp"\n'
new_inc = '#include "news.hpp"\n#include "shop_view.hpp"\n'
if 'news.hpp' not in text:
    assert text.count(old_inc) == 1, "include anchor"
    text = text.replace(old_inc, new_inc)

assert text != original
MAIN.write_bytes(text.encode("utf-8"))
print("patched", MAIN, len(original), "->", len(text))
