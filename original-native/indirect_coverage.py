"""Inspect dispatch descriptors and unit records without loading executable code."""
from array import array
from bisect import bisect_left
from hashlib import sha256
import json
from mmap import mmap, ACCESS_READ
from pathlib import Path
import re
import struct

from aot_indirect_targets import FIXTURE, MODULES, analyze, canonical, targets
from r10_runtime import R10Error


def require(condition, message):
    if not condition:
        raise R10Error("indirect AOT: " + message)


def u32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


def u64(data, offset):
    return struct.unpack_from("<Q", data, offset)[0]


def pe_entries(data):
    pe = u32(data, 60)
    require(data[pe:pe+6] == b"PE\0\0\x64\x86", "invalid x64 DLL")
    opt = pe + 24
    sections = opt + struct.unpack_from("<H", data, pe + 20)[0]
    ranges = [struct.unpack_from("<8sIIII", data, sections + i*40)
              for i in range(struct.unpack_from("<H", data, pe + 6)[0])]

    def view(rva, n):
        for _, size, base, length, start in ranges:
            if base <= rva and rva + n <= base + min(length, size):
                offset = start + rva - base
                if offset + n <= len(data):
                    return data[offset:offset+n]
        raise R10Error("invalid PE section range")

    export = view(u32(data, opt + 112), 40)
    count, functions, names, ordinals = struct.unpack_from("<4I", export, 24)
    require(count == 1 and view(u32(view(names, 4), 0), 15) == b"snx_lib_module\0", "descriptor export")
    index = struct.unpack("<H", view(ordinals, 2))[0]
    pc = u32(view(functions + 4 * index, 4), 0)
    code = view(pc, 82)
    # Older LLVM emits the descriptor's count and pointers directly from the
    # export thunk. Newer LLVM first materializes the same ABI-18 descriptor
    # in .bss. Read its count and array addresses from the thunk because .bss
    # has no file-backed bytes.
    if (code[:2] == b"\xc7\x05" and u32(code, 6) == 18 and code[10:13] == b"\x48\xc7\x05"
            and code[21:24] == code[35:38] == b"\x48\x8d\x05"):
        n = u32(code, 17)
        address_rva = pc + 28 + struct.unpack_from("<i", code, 24)[0]
        function_rva = pc + 42 + struct.unpack_from("<i", code, 38)[0]
    elif (code[:2] == b"\xc7\x05" and u32(code, 6) == 18 and code[10:13] == b"\x48\x8d\x05"
          and code[17:20] == b"\x48\xc7\x05" and code[28:31] == b"\x48\x8d\x0d"
          and code[35:38] == b"\x48\x89\x0d" and code[42:45] == b"\x48\x8d\x0d"
          and code[49:52] == b"\x48\x89\x0d" and code[56:59] == b"\x48\xc7\x05"
          and code[67:70] == b"\x48\x8d\x0d" and code[74:77] == b"\x48\x89\x0d" and code[81] == 0xc3):
        descriptor = pc + 10 + struct.unpack_from("<i", code, 2)[0]
        returned = pc + 17 + struct.unpack_from("<i", code, 13)[0]
        count_field = pc + 28 + struct.unpack_from("<i", code, 20)[0]
        address_field = pc + 42 + struct.unpack_from("<i", code, 38)[0]
        function_field = pc + 56 + struct.unpack_from("<i", code, 52)[0]
        zero_field = pc + 67 + struct.unpack_from("<i", code, 59)[0]
        extra_field = pc + 81 + struct.unpack_from("<i", code, 77)[0]
        require((returned, count_field, address_field, function_field, zero_field, extra_field) ==
                (descriptor, descriptor + 8, descriptor + 16, descriptor + 24,
                 descriptor + 32, descriptor + 40), "invalid ABI-18 descriptor fields")
        n = struct.unpack_from("<I", code, 24)[0]
        address_rva = pc + 35 + struct.unpack_from("<i", code, 31)[0]
        function_rva = pc + 49 + struct.unpack_from("<i", code, 45)[0]
    else:
        raise R10Error("indirect AOT: unknown descriptor format")
    require(0 < n <= 2_000_000, "invalid descriptor count")
    addresses = view(address_rva, n*8)
    pointers = view(function_rva, n*8)
    image = u64(data, opt + 24)
    text, = [(image + base, image + base + length) for name, length, base, _, _ in ranges if name.rstrip(b"\0") == b".text"]
    require(all(text[0] <= pc < text[1] for pc in memoryview(pointers).cast("Q")), "missing compiled function")
    return array("Q", addresses)


def intel_entries(data):
    require(data[:8] == b"snx-objs" and u64(data, 8) > 0, "invalid Intel object bundle")
    obj = data[24:24 + u64(data, 16)]
    require(obj[:6] == b"\x7fELF\x02\x01" and obj[18:20] == b"\x3e\x00", "invalid descriptor object")
    sec = [struct.unpack_from("<IIQQQQIIQQ", obj, u64(obj, 40) + 64*i)
           for i in range(struct.unpack_from("<H", obj, 60)[0])]

    def body(row):
        require(row[4] + row[5] <= len(obj), "truncated ELF section")
        return obj[row[4]:row[4]+row[5]]

    symbols, = [s for s in sec if s[1] == 2]
    names = body(sec[symbols[6]])
    found = {}
    for name, _, _, part, offset, size in struct.iter_unpack("<IBBHQQ", body(symbols)):
        if names.startswith(b"snx_lib_", name):
            found[names[name:names.index(0, name)]] = part, offset, size
    require({b"snx_lib_addresses", b"snx_lib_functions"} <= found.keys(), "descriptor symbols missing")
    part, start, length = found[b"snx_lib_addresses"]
    addresses = body(sec[part])[start:start+length]
    part, start, size = found[b"snx_lib_functions"]
    require(len(addresses) == length == size, "descriptor count mismatch")
    relocs, = [s for s in sec if s[1] == 4 and s[7] == part]
    entries = struct.iter_unpack("<QQq", body(relocs))
    require(relocs[5] == length*3 and all(offset == start + 8*i and (info >> 32) and (info & 0xffffffff) == 1
                                           for i, (offset, info, _) in enumerate(entries)), "missing code relocations")
    return array("Q", addresses)


def main_entries(path):
    try:
        with path.open("rb") as file, mmap(file.fileno(), 0, access=ACCESS_READ) as data:
            entries = pe_entries(data) if path.suffix == ".dll" else intel_entries(data)
        require(len(entries) > 65537 and all(entries[i-1] < entries[i] for i in range(1, len(entries))),
                "unordered descriptor addresses")
        return entries
    except (ValueError, IndexError, struct.error) as exc:
        raise R10Error("invalid dispatch table") from exc


def unit_entries(data):
    require(data[:8] == b"SNXJIT01" and data[12:31].startswith(b"rfl-fp-entry abi=18"), "unit ABI")
    at = 12 + u32(data, 8)
    entries = set()
    while at < len(data):
        require(data[at:at+4] == b"SNJR", "invalid unit")
        end = at + 12 + u64(data, at+4)
        require(end + 8 <= len(data), "truncated unit")
        at += 12
        at += 2 + struct.unpack_from("<H", data, at)[0]
        n = u32(data, at)
        at += 4
        require(0 < n <= (end-at)//32, "invalid function count")
        for _ in range(n):
            first, leaders = struct.unpack_from("<QI", data, at)
            at += 12
            require(0 < leaders <= (end-at)//8, "invalid leader count")
            entries.add(first)
            entries.update(memoryview(data)[at:at+8*leaders].cast("Q"))
            at += leaders*8
            at += 4 + u32(data, at)*12 + 16
        require(at + 8 < end and at + 8 + u64(data, at) == end, "invalid unit object")
        at = end + 8
    require(at == len(data) and entries, "empty or incomplete cache")
    return entries


def inspect(manifest, module, units, bases):
    main = main_entries(module)
    extra = unit_entries(units.read_bytes())
    report = {}
    samples = json.loads(FIXTURE.read_bytes())["tables"]
    for name in MODULES:
        library = manifest["modules"][name]
        base = bases[name]

        def main_hit(offset):
            i = bisect_left(main, base+offset)
            return i < len(main) and main[i] == base+offset

        values = targets(library)
        known = {int(x, 16) for row in samples if row["module"] == name for x in row["targets"]}
        cached = [x for x in values if not main_hit(x) and base+x in extra]
        missing = [x for x in values if not main_hit(x) and base+x not in extra]
        report[name] = dict(base=base, sha256=library["sha256"], total=len(values),
                            priority=len(known), missing=missing, units=cached,
                            tables=[dict(branch=t["branch"], targets=sorted(set(t["targets"])),
                                         missing=sorted(set(t["targets"]).intersection(missing)))
                                    for t in library["tables"]],
                            unresolved=library["unresolved"],
                            pending_returns=[x for x in library["returns"] if not main_hit(x) and base+x not in extra])
    return report


def verify_outputs(apk, log, module, units, out):
    manifest = analyze(apk)
    digest = sha256(canonical(manifest)).hexdigest()
    images = re.findall(r"AOT image (\S+) base=(0x[0-9a-f]+)", log)
    bases = {name: int(addr, 16) for name, addr in images}
    require(len(images) == len(MODULES) and set(bases) == set(MODULES), "missing guest image base")
    report = inspect(manifest, module, units, bases)
    total = sum(item["total"] for item in report.values())
    checks = re.findall(r"AOT indirect mode=cache-only covered=(\d+)/(\d+) sha256=([a-f0-9]{64})", log)
    require(checks == [(str(total), str(total), digest)], "post-init coverage mismatch")
    payload = canonical(dict(targets_sha256=digest, modules=report))
    out.mkdir(parents=True, exist_ok=True)
    (out / "indirect-coverage-report.json").write_bytes(payload)
    (out / "indirect-targets.json").write_bytes(canonical(manifest))
    require(not any(item["missing"] for item in report.values()), "static dispatch gaps")
    return dict(targets_sha256=digest, detail_sha256=sha256(payload).hexdigest(),
                post_init=total, static=total, total=total, priority=sum(item["priority"] for item in report.values()))
