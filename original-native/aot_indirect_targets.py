"""Build-time AArch64 switch analysis for the pinned SHUTTLE guest images."""
from __future__ import annotations

import argparse
from bisect import bisect_right
from collections import defaultdict
from hashlib import sha256
import json
from pathlib import Path
import struct
from zipfile import ZipFile

from inputs import APK, GAME, SHUTTLE_CORE, check_file

MODULES = ("libPVZ2.so", "libczProject.so", "libc++_shared.so", "libcrashlytics.so", "libNimble.so")
FIXTURE = Path(__file__).with_name("aot-regressions.json")
SUPPLEMENT = FIXTURE.with_name("aot-supplement.json")


def canonical(value):
    return json.dumps(value, separators=(",", ":"), sort_keys=True).encode("ascii")


def signed(value, bits):
    return value - ((value >> (bits - 1)) << bits)


class Image:
    """File-backed PT_LOAD views. Only executable instructions can become destinations."""

    def __init__(self, data):
        self.data = data
        if data[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<H", data, 18)[0] != 183:
            raise ValueError("expected a little-endian AArch64 ELF64 library")
        ph, sh = struct.unpack_from("<QQ", data, 32)
        ps, pn, ss, sn, strings = struct.unpack_from("<HHHHH", data, 54)
        self.loads = []
        for i in range(pn):
            kind, flags, offset, addr, _, size = struct.unpack_from("<IIQQQQ", data, ph + ps * i)
            if kind == 1:
                if offset + size > len(data):
                    raise ValueError("truncated PT_LOAD")
                self.loads.append((addr, addr + size, offset, flags))
        headers = [struct.unpack_from("<IIQQQQ", data, sh + ss * i) for i in range(sn)]
        names = headers[strings][4]
        self.sections = {}
        for idx, kind, flags, addr, offset, size in headers:
            name = data[names + idx:data.index(0, names + idx)].decode("ascii")
            if flags & 2 and kind != 8:
                self.sections[name] = (addr, size)
        start, size = self.sections[".text"]
        self.start, self.end = start, start + size
        self.words = memoryview(self.view(start, size, 5)).cast("I")
        self.relocations = {}
        if ".rela.dyn" in self.sections:
            for slot, info, addend in struct.iter_unpack("<QQq", self.view(*self.sections[".rela.dyn"])):
                if info == 1027:  # R_AARCH64_RELATIVE
                    self.relocations[slot] = addend
                elif info & 0xffffffff == 257 and ".dynsym" in self.sections:  # R_AARCH64_ABS64
                    symbols, size = self.sections[".dynsym"]
                    offset = (info >> 32) * 24
                    if offset + 24 <= size:
                        _, kind, _, section, value, _ = struct.unpack("<IBBHQQ", self.view(symbols + offset, 24))
                        if section and kind & 15 == 2 and self.start <= value + addend < self.end:
                            self.relocations[slot] = value + addend
        self.starts = [start]
        if ".eh_frame_hdr" in self.sections:
            addr, length = self.sections[".eh_frame_hdr"]
            hdr = self.view(addr, length)
            if hdr[:4] == b"\x01\x1b\x03\x3b":
                count = struct.unpack_from("<I", hdr, 8)[0]
                self.starts += [addr + off for off, _ in struct.iter_unpack("<ii", hdr[12:12 + count * 8])
                                if start < addr + off < self.end]
        self.starts = sorted(set(self.starts))

    def view(self, addr, size, required=4):
        for lo, hi, offset, flags in self.loads:
            if flags & required == required and lo <= addr and 0 <= size <= hi - addr:
                p = offset + addr - lo
                return self.data[p:p + size]
        raise ValueError("unmapped range")

    def word(self, pc):
        if pc & 3 or not self.start <= pc < self.end:
            raise ValueError("invalid instruction address")
        return self.words[(pc - self.start) // 4]

    def read_targets(self, table, width, count, anchor, shift):
        if width not in (1, 2, 4, 8) or not (1 <= count <= 4096) or table % width:
            raise ValueError("invalid table dimensions")
        # Relocation slots can live in RELRO. Plain deltas must be immutable.
        if width != 8 and any(flags & 2 and lo < table + count * width and table < hi
                              for lo, hi, _, flags in self.loads):
            raise ValueError("writable relative table")
        data = self.view(table, width * count)
        targets = []
        for i in range(count):
            if width == 8:
                target = self.relocations.get(table + i * width)
                if target is None:
                    raise ValueError("unresolved absolute slot")
            else:
                raw = int.from_bytes(data[i*width:(i+1)*width], "little", signed=width == 4)
                target = anchor + (raw << shift)
            self.word(target)
            targets.append(target)
        return targets


def writes(w, reg):
    """Conservative GPR definition test, including load pairs and address writeback."""
    if w & 0xfc000000 == 0x94000000 or w & 0xfffffc1f == 0xd63f0000:
        return not 19 <= reg <= 28
    if w & 0x7c000000 == 0x14000000 or w & 0xff000010 == 0x54000000 or w & 0x7c000000 == 0x34000000:
        return False
    if w & 0x0a000000 == 0x08000000:
        pair = w & 0x3a000000 == 0x28000000
        if (pair and w & (1 << 23) or w & 0x3b200400 == 0x38000400) and w >> 5 & 31 == reg:
            return True
        if w & (1 << 26) or not (w & (1 << 22) or not pair and w & (1 << 23)):
            return False
        if pair and w >> 10 & 31 == reg:
            return True
    if w & 0x0e000000 == 0x0e000000:
        # Scalar FP arithmetic and vector writes use a separate register file.
        return w & 0x5f20fc00 == 0x1e200000 and (w >> 16 & 7) in (0, 1, 4, 5, 6) and w & 31 == reg
    return w & 31 == reg


def copied(w):
    if w & 0x7fe0ffe0 == 0x2a0003e0:
        return w >> 16 & 31
    if w & 0xfffffc00 == 0x92407c00:
        return w >> 5 & 31
    return None


def definition(image, pc, reg, lower):
    for at in range(pc - 4, lower - 1, -4):
        w = image.word(at)
        if writes(w, reg):
            return at, w
    raise ValueError("unknown register definition")


def reaching_definition(image, pc, reg, lower):
    """Follow alternate predecessors when the preceding block is an early exit."""
    edges = defaultdict(list)
    for src in range(lower, pc, 4):
        op = image.word(src)
        if op & 0xfc000000 == 0x14000000:
            delta = signed(op & 0x3ffffff, 26)
        elif op & 0xff000010 == 0x54000000 or op & 0x7e000000 == 0x34000000:
            delta = signed((op >> 5) & 0x7ffff, 19)
        elif op & 0x7e000000 == 0x36000000:
            delta = signed((op >> 5) & 0x3fff, 14)
        else:
            continue
        edges[src + 4 * delta].append(src)
    work, seen, found = [pc], set(), set()
    while work:
        at = work.pop()
        if at in seen:
            continue
        seen.add(at)
        if at <= lower:
            raise ValueError("unresolved table address")
        work.extend(edges.get(at, ()))
        w = image.word(at - 4)
        if w & 0xfc000000 == 0x14000000 or w & 0xfffffc1f in (0xd61f0000, 0xd65f0000):
            continue
        if writes(w, reg):
            found.add((at - 4, w))
        else:
            work.append(at - 4)
    if len(found) != 1:
        raise ValueError("unresolved table address")
    return found.pop()


def address(image, pc, reg, lower, depth=0):
    if depth > 6 or reg == 31:
        raise ValueError("unknown address")
    at, w = definition(image, pc, reg, lower)
    if w & 0x1f000000 != 0x10000000 and w & 0xff800000 != 0x91000000 and copied(w) is None:
        at, w = reaching_definition(image, pc, reg, lower)
    if w & 0x1f000000 == 0x10000000:  # ADR / ADRP
        delta = signed(((w >> 5 & 0x7ffff) << 2) | (w >> 29 & 3), 21)
        return (at & ~4095) + (delta << 12) if w >> 31 else at + delta
    if w & 0xff800000 == 0x91000000:
        add = (w >> 10 & 4095) << (12 if w & (1 << 22) else 0)
        return add + address(image, at, w >> 5 & 31, lower, depth + 1)
    if copied(w) is not None and w >> 31:
        return address(image, at, copied(w), lower, depth + 1)
    raise ValueError("unresolved table address")


def compare(image, at, reg, lower, inclusive):
    for pc in range(at - 4, max(lower - 4, at - 100), -4):
        w = image.word(pc)
        if w & 0x7f80001f == 0x7100001f:
            guarded = w >> 5 & 31
            if reg != guarded:
                try:
                    a, op = definition(image, pc, reg, max(pc - 96, lower))
                    if copied(op) != guarded or any(writes(image.word(k), guarded) for k in range(a+4, pc, 4)):
                        break
                except ValueError:
                    break
            return ((w >> 10 & 4095) << (12 if w & (1 << 22) else 0)) + inclusive
        # Calls and flag-setting integer or floating-point instructions kill NZCV.
        if writes(w, reg):
            if copied(w) is None:
                break
            reg = copied(w)
        if (w & 0x7c000000 == 0x14000000 or w & 0xfe000000 == 0xd6000000 or
                w & 0x3f000000 in (0x2b000000, 0x31000000, 0x3a000000) or
                w & 0x7f000000 in (0x72000000, 0x6a000000) or w & 0x1fe0fc00 == 0x1e202000):
            break
    return 0


def masked_bound(image, at, word, lower):
    # Two ANDs of the same source, one for the guard and one for addressing.
    source = word >> 5 & 31
    for prev in range(at - 4, max(at - 100, lower - 4), -4):
        op = image.word(prev)
        if op & 0x7fbfffe0 == word & 0x7fbfffe0:
            alias = op & 31
            for branch in range(prev + 4, at, 4):
                w = image.word(branch)
                if w & 0xff00001f in (0x54000008, 0x54000002):
                    limit = compare(image, branch, alias, prev + 4, (w & 15) == 8)
                    if limit:
                        return limit
                if writes(w, alias):
                    break
            break
        if writes(op, source):
            break
    return 0


def bound(image, load, reg, lower, incoming):
    for at in range(load - 4, lower - 1, -4):
        w = image.word(at)
        incoming_bounds = [compare(image, src, reg, lower, cond == 9)
                           for src, cond in incoming.get(at + 4, ()) if lower <= src < load]
        if incoming_bounds and all(incoming_bounds) and len(set(incoming_bounds)) == 1:
            return incoming_bounds[0], "incoming"
        if w & 0xff00001f in (0x54000008, 0x54000002):  # B.HI / B.HS
            dest = at + 4 * signed((w >> 5) & 0x7ffff, 19)
            if not at < dest <= load:
                count = compare(image, at, reg, lower, (w & 15) == 8)
                if count:
                    return count, "guard"
        if w & 0xfc000000 == 0x14000000 or w & 0xfffffc1f in (0xd61f0000, 0xd65f0000):
            break
        if writes(w, reg):
            if copied(w) is not None:
                reg = copied(w)
            elif w & 0x7fbf0000 == 0x12000000:
                limit = masked_bound(image, at, w, lower)
                if limit:
                    return limit, "masked-guard"
                if (w >> 10 & 63) < 5:
                    return 2 << (w >> 10 & 63), "mask"
                break
            else:
                break
    raise ValueError("unproven index limit")


def shape(image, pc, lower):
    target = image.word(pc) >> 5 & 31
    at, add = definition(image, pc, target, max(lower, pc - 64))
    if add & 0xffe00000 == 0x8b000000:
        shift = add >> 10 & 63
        load, w = definition(image, at, add >> 16 & 31, max(lower, at - 32))
        anchor_reg = add >> 5 & 31
    else:
        shift, load, w, anchor_reg = 0, at, add, None
    width = {0x38600800: 1, 0x78600800: 2, 0xb8a00800: 4, 0xf8600800: 8}.get(w & 0xffe00c00)
    if not width or (width == 8) != (anchor_reg is None) or shift not in (0, 2):
        raise ValueError("not a switch")
    if w >> 13 & 7 not in (2, 3, 6, 7) or width > 1 and not w & 4096:
        raise ValueError("unsupported load extension")
    base = address(image, load, w >> 5 & 31, lower)
    anchor = address(image, at, anchor_reg, lower) if anchor_reg is not None else 0
    return load, w >> 16 & 31, base, width, anchor, shift


def scan(data):
    image = Image(data)
    incoming = defaultdict(list)
    branches, returns = [], []
    for idx, w in enumerate(image.words):
        if w & 0xfffffc1f == 0xd61f0000:
            branches.append(image.start + idx * 4)
        elif w & 0xfffffc1f == 0xd63f0000:
            returns.append(image.start + idx * 4 + 4)
        elif w & 0xff00001f in (0x54000009, 0x54000003):
            pc = image.start + idx * 4
            incoming[pc + 4 * signed(w >> 5 & 0x7ffff, 19)].append((pc, w & 15))
    tables, unresolved = [], []
    for pc in branches:
        lower = image.starts[bisect_right(image.starts, pc) - 1]
        try:
            load, reg, table, width, anchor, shift = shape(image, pc, lower)
        except ValueError as exc:
            if str(exc) == "unresolved table address":
                unresolved.append(dict(branch=pc, reason=str(exc)))
            continue
        try:
            count, proof = bound(image, load, reg, lower, incoming)
            targets = image.read_targets(table, width, count, anchor, shift)
        except ValueError as exc:
            unresolved.append(dict(branch=pc, reason=str(exc)))
            continue
        tables.append(dict(branch=pc, table=table, width=width, anchor=anchor, shift=shift,
                           proof=proof, targets=targets))
    return dict(sha256=sha256(data).hexdigest(), branches=len(branches), tables=tables,
                unresolved=unresolved, returns=returns)


def targets(module):
    return sorted({v for t in module["tables"] for v in t["targets"]} | set(module.get("supplemental_returns", [])))


def supplement(module, data, record):
    """Pinned candidate extents are coverage hints, never proof of a caller's index range."""
    if module["sha256"] != record["sha256"] or sha256(data).hexdigest() != record["sha256"]:
        raise ValueError("supplement is for another library")
    image = Image(data)
    pending = {v["branch"]: v for v in module["unresolved"]}
    limits = {t["table"] for t in module["tables"]} | {int(v[0], 16) for v in record["extents"].values()}
    for key, (address, count) in record["extents"].items():
        pc = int(key, 16)
        index = bisect_right(image.starts, pc)
        start = image.starts[index - 1]
        end = image.starts[index] if index < len(image.starts) else image.end
        _, _, table, width, anchor, shift = shape(image, pc, start)
        if (pending.pop(pc)["reason"] != "unproven index limit" or table != int(address, 16)
                or any(table < v < table + count * width for v in limits)):
            raise ValueError(f"invalid supplemental table at {pc:#x}")
        entries = image.read_targets(table, width, count, anchor, shift)
        if width != 8 and any(not start <= x < end for x in entries):
            raise ValueError(f"supplement leaves function at {pc:#x}")
        module["tables"].append(dict(branch=pc, table=table, width=width, anchor=anchor, shift=shift,
                                     proof="pinned-candidate", targets=entries))
    module["tables"].sort(key=lambda t: t["branch"])
    for key, kind in record["dynamic"].items():
        row = pending[int(key, 16)]
        if row["reason"] != "unresolved table address":
            raise ValueError("dynamic classification disagrees with scan")
        row["kind"] = kind
    module["unresolved"] = list(pending.values())
    returns = [int(pc, 16) for pc in record["blr_returns"]]
    if returns != sorted(set(returns)) or not set(returns).issubset(module["returns"]):
        raise ValueError("invalid supplemental BLR return")
    module["supplemental_returns"] = returns
    module["return_classes"] = {}
    for pc in returns:
        op = image.word(pc)
        kind = ("branch" if op & 0xfc000000 == 0x14000000 else
                "memory" if op & 0x0a000000 == 0x08000000 else
                "move" if copied(op) is not None else "other")
        module["return_classes"].setdefault(kind, []).append(pc)


def validate_samples(modules):
    reference = json.loads(FIXTURE.read_bytes())
    if reference["apk_sha256"] != APK[2]:
        raise ValueError("regression inputs are for another APK")
    index = {(name, row["branch"]): row["targets"] for name, module in modules.items() for row in module["tables"]}
    expected = {(row["module"], int(row["branch"], 16)): [int(x, 16) for x in row["targets"]]
                for row in reference["tables"]}
    diff = [f"{lib}+{pc:#x}" for (lib, pc), values in expected.items() if index.get((lib, pc)) != values]
    if diff or len(expected) != 10 or len({(m, v) for (m, _), vals in expected.items() for v in vals}) != 58:
        raise ValueError(f"incorrect switch regression map: {diff}")


def apply_runtime_dispatch(module, data, record):
    """Add a pinned table whose missing target was observed in cache-only gameplay."""
    if module["sha256"] != record["module_sha256"] or sha256(data).hexdigest() != record["module_sha256"]:
        raise ValueError("runtime dispatch fixture is for another library")
    image = Image(data)
    branch = int(record["branch"], 16)
    table = int(record["table"], 16)
    anchor = int(record["anchor"], 16)
    fault = int(record["fault"], 16)
    lower = image.starts[bisect_right(image.starts, branch) - 1]
    if image.word(branch) & 0xfffffc1f != 0xd61f0000:
        raise ValueError("runtime dispatch fixture no longer points at BR")
    load, reg, actual_table, width, actual_anchor, shift = shape(image, branch, lower)
    expected_shape = (table, record["width"], anchor, record["shift"])
    if (actual_table, width, actual_anchor, shift) != expected_shape:
        raise ValueError("runtime dispatch fixture no longer matches the table shape")
    table_data = image.view(table, record["count"] * width)
    if table_data.hex() != record["table_bytes"]:
        raise ValueError("runtime dispatch table bytes changed")
    actual = image.read_targets(table, width, record["count"], anchor, shift)
    expected = [int(value, 16) for value in record["targets"]]
    if actual != expected or fault not in actual:
        raise ValueError("runtime dispatch targets do not match the pinned regression")

    present = [row for row in module["tables"] if row["branch"] == branch]
    if present:
        if len(present) != 1 or present[0]["targets"] != actual:
            raise ValueError("runtime dispatch conflicts with the static scan")
        return
    unresolved = [row for row in module["unresolved"] if row["branch"] == branch]
    if len(unresolved) != 1 or unresolved[0]["reason"] != "unproven index limit":
        raise ValueError("runtime dispatch is not the expected unresolved branch")
    module["unresolved"].remove(unresolved[0])
    module["tables"].append(dict(branch=branch, table=table, width=width, anchor=anchor, shift=shift,
                                 proof="pinned-runtime-regression", targets=actual))
    module["tables"].sort(key=lambda row: row["branch"])


def analyze(apk):
    check_file(apk, *APK[1:])
    with ZipFile(apk) as archive:
        images = {name: archive.read(f"lib/arm64-v8a/{name}") for name in MODULES}
        modules = {name: scan(data) for name, data in images.items()}
    if modules[MODULES[0]]["sha256"] != GAME[2] or modules[MODULES[1]]["sha256"] != SHUTTLE_CORE[2]:
        raise ValueError("library identity mismatch")
    reference = json.loads(FIXTURE.read_bytes())
    for record in reference.get("runtime_dispatches", []):
        module = record.get("module")
        if module not in modules:
            raise ValueError("runtime dispatch fixture names an unknown library")
        apply_runtime_dispatch(modules[module], images[module], record)
    for name, record in json.loads(SUPPLEMENT.read_bytes()).items():
        supplement(modules[name], images[name], record)
    validate_samples(modules)
    return dict(apk_sha256=APK[2], modules=modules)


def header(manifest):
    digest = sha256(canonical(manifest)).hexdigest()
    lines = [f'#define SHUTTLE_INDIRECT_SHA256 "{digest}"',
             'static const char *const shuttle_module_names[] = {',
             *(f'    "{name}",' for name in MODULES), '};',
             'static const struct { uint32_t index, offset, branch; } shuttle_indirect[] = {']
    for idx, name in enumerate(MODULES):
        owners = {v: row["branch"] for row in manifest["modules"][name]["tables"] for v in row["targets"]}
        for pc in manifest["modules"][name].get("supplemental_returns", []):
            owners.setdefault(pc, pc - 4)
        lines.extend(f'    {{{idx}, {v:#x}, {owners[v]:#x}}},' for v in sorted(owners))
    return "\n".join(lines + ["};", ""])


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--apk", type=Path, required=True)
    cli.add_argument("--out", type=Path, required=True)
    args = cli.parse_args()
    manifest = analyze(args.apk)
    args.out.mkdir(exist_ok=True, parents=True)
    for lib, module in manifest["modules"].items():
        print(lib, len(module["tables"]), "tables,", len(targets(module)), "targets,", len(module["unresolved"]), "pending")
    (args.out / "indirect-targets.json").write_bytes(canonical(manifest))
    (args.out / "shuttle-indirect.h").write_bytes(header(manifest).encode("ascii"))
