# -*- coding: utf-8 -*-
"""`--help` offers `--index <row>` for `--shop-screen`, but the parser only accepted it for
`--almanac`, so `--shop-screen content --page 2 --index 0` died with
`unknown --shop-screen option: --index`."""
import pathlib

MAIN = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\native\src\main.cpp")
text = MAIN.read_text(encoding="utf-8")

old = '                } else if (flag == "--index" && screen == "--almanac") {\n'
new = ('                } else if (flag == "--index" &&\n'
       '                           (screen == "--almanac" || screen == "--shop-screen")) {\n'
       '                    // The almanac pages and the shop rows both take a cursor index.\n')
assert text.count(old) == 1, "index anchor"
text = text.replace(old, new)
MAIN.write_bytes(text.encode("utf-8"))
print("patched --index for --shop-screen")
