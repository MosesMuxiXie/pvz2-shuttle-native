# -*- coding: utf-8 -*-
"""Temporary instrumentation: print the concrete exception type in main's handler."""
import pathlib

MAIN = pathlib.Path(r"D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\native\src\main.cpp")
text = MAIN.read_text(encoding="utf-8")

old = '    } catch (const std::exception& e) {\n        std::cerr << "error: " << e.what() << \'\\n\';'
new = ('    } catch (const std::exception& e) {\n'
       '        std::cerr << "debug-type: " << typeid(e).name() << \'\\n\';\n'
       '        std::cerr << "error: " << e.what() << \'\\n\';')
assert text.count(old) == 1, "catch anchor"
text = text.replace(old, new)

if "#include <typeinfo>" not in text:
    anchor = "#include <optional>\n"
    assert anchor in text, "include anchor"
    text = text.replace(anchor, anchor + "#include <typeinfo>\n", 1)

MAIN.write_bytes(text.encode("utf-8"))
print("instrumented")
