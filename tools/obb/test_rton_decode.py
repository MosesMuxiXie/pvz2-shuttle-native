#!/usr/bin/env python
"""Minimal byte fixtures for the RTON tag semantics.

`docs/audits/2026-11-11-data-crosscheck.md` (D01) found five tag families
that the home-grown decoder reads with the wrong type: zero literals became
`None`, `0x20` was unsigned, `0x25`/`0x45` dropped their sign, and `0x84`
swallowed the following key.  Each fixture below is one document laid out as

    "RTON" u32(version) <dict body> 0xFF "DONE"

so the expected value is unambiguous.  Run with:

    python tools/obb/test_rton_decode.py
"""

import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]
                       / "docs" / "evidence" / "obb"))
import rton_decode as rton  # noqa: E402


def string(text):
    data = text.encode("utf-8")
    return bytes([0x90]) + bytes([len(data)]) + data


def document(body):
    return b"RTON" + struct.pack("<I", 1) + body + b"\xff" + b"DONE"


def entry(key, value):
    return string(key) + value


CASES = []


def case(name):
    def register(fn):
        CASES.append((name, fn))
        return fn
    return register


@case("int32 zero literal is an integer")
def zero_integer():
    doc = rton.decode_document(document(entry("x", b"\x21")))["doc"]
    assert doc == {"x": 0} and isinstance(doc["x"], int), doc


@case("float zero literal is a float")
def zero_float():
    doc = rton.decode_document(document(entry("x", b"\x23")))["doc"]
    assert doc == {"x": 0.0} and isinstance(doc["x"], float), doc


@case("0x20 is a signed int32")
def signed_int32():
    body = entry("x", b"\x20" + struct.pack("<i", -2))
    doc = rton.decode_document(document(body))["doc"]
    assert doc == {"x": -2}, doc


@case("0x25 and 0x45 are ZigZag varints")
def zigzag():
    body = entry("x", b"\x25" + bytes([3])) + entry("y", b"\x45" + bytes([4]))
    doc = rton.decode_document(document(body))["doc"]
    assert doc == {"x": -2, "y": 2}, doc


@case("0x84 is an empty reference, not an annotation")
def empty_reference():
    doc = rton.decode_document(document(entry("x", b"\x84")))["doc"]
    assert rton.to_plain(doc) == {"x": "RTID(0)"}, doc


@case("an empty reference keeps the following key")
def empty_reference_keeps_next_key():
    body = entry("x", b"\x84") + entry("y", b"\x20" + struct.pack("<i", 2))
    doc = rton.decode_document(document(body))["doc"]
    assert rton.to_plain(doc) == {"x": "RTID(0)", "y": 2}, doc


def main():
    failures = 0
    for name, fn in CASES:
        try:
            fn()
        except Exception as error:  # noqa: BLE001 - report every fixture
            failures += 1
            print("FAIL %s: %s" % (name, error))
        else:
            print("ok   %s" % name)
    print("cases=%d failures=%d" % (len(CASES), failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
