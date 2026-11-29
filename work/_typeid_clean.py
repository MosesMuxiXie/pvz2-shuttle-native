# -*- coding: utf-8 -*-
"""Remove the temporary exception-type print added while hunting the news bug."""
import pathlib

MAIN = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\native\src\main.cpp")
text = MAIN.read_text(encoding="utf-8")

probe = '        std::cerr << "debug-type: " << typeid(e).name() << \'\\n\';\n'
assert text.count(probe) == 1, "probe line not found"
text = text.replace(probe, "")

inc = "#include <typeinfo>\n"
if inc in text:
    text = text.replace(inc, "", 1)

assert "debug-type" not in text
MAIN.write_bytes(text.encode("utf-8"))
print("cleaned")
