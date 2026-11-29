# -*- coding: utf-8 -*-
"""obb_art.py -- extract SHUTTLE (PvZ2 SHU) art from the 1BSR v4 OBB.

Why this tool exists
--------------------
`work/obb_unpack.py` (pyvz2) fails on this build for two independent reasons:

  1. the per-subgroup *name table* inside the RSG/`pgsr` INFO block is not the
     pyvz2 "char + u24 prefix-expiry" stream, so names decode to garbage
     (`OSError: [Errno 22] Invalid argument: 'work\\obb_files\\<mojibake>'`);
  2. every subgroup carries either a data stream or an image stream, never
     both, so the other one is `None` and indexing it raises
     `TypeError: 'NoneType' object is not subscriptable`.

This tool therefore never reads the name table. It addresses subgroups by
their (readable) subgroup name from the RSB SUBGROUP_INFO table and unpacks the
streams directly:

    * data stream   -> PopAnim (PAM) animation package, magic 0xBAF01954
    * image stream  -> raw RGBA page described by the RSB PTX_INFO table

The animation format in this build is **PopAnim, not DragonBones**. To feed the
existing DragonBones desktop view we convert PAM -> DragonBones 5.5
(skeleton/atlas/meta) around the *real* texture page.

CLI
---
    python tools/obb_art.py --probe
    python tools/obb_art.py --one PLANTSUNFLOWER
    python tools/obb_art.py --one PLANTSUNFLOWER --repeat 2
    python tools/obb_art.py --all --limit 2

Only files under --out (default PvZ2SHUTTLE/assets/db/shuttle) are written.
"""
from __future__ import annotations

import argparse
import glob
import hashlib
import io
import json
import os
import struct
import sys
import time
from datetime import datetime, timezone


ZSTD_MAGIC = b"\x28\xb5\x2f\xfd"
PAM_MAGIC = 0xBAF01954

# PopAnim frame flag bits (pam-codec src/types.rs FrameFlags)
F_REMOVES, F_ADDS, F_MOVES, F_FRAME_NAME, F_STOP, F_COMMANDS = 1, 2, 4, 8, 16, 32
# PopAnim move flag bits (pam-codec src/types.rs MoveFlags).
# NOTE: an earlier pass of this file used 0x800/0x100/0x200/0x4000/0x2000 for
# SRC_RECT/COLOR/ANIM_FRAME_NUM/LONG_COORDS/ROTATE, which desynchronised the
# frame stream right after the first record.  These are the authoritative bits.
MOVE_SRC_RECT = 32768
MOVE_ROTATE = 16384
MOVE_COLOR = 8192
MOVE_MATRIX = 4096
MOVE_LONG_COORDS = 2048
MOVE_ANIM_FRAME_NUM = 1024

# RSG / pgsr header, byte offsets (see pyvz2 OBBEdit/unpack.py and work/obb_unpack.py)
RSG = dict(VERSION=4, FLAGS=16, HDRLEN=20, DATA_OFF=24, DATA_CSIZE=28,
           DATA_DSIZE=32, IMG_OFF=40, IMG_CSIZE=44, IMG_DSIZE=48,
           INFO_SIZE=72, INFO_OFFSET=76)

# RSB top-level u32 slots
H = dict(MAGIC=0, VERSION=1, HEADER_SIZE=3, FILE_LIST_SIZE=4, FILE_LIST_OFFSET=5,
         SUBGROUP_LIST_SIZE=8, SUBGROUP_LIST_OFFSET=9,
         SUBGROUP_INFO_ENTRIES=10, SUBGROUP_INFO_OFFSET=11, SUBGROUP_INFO_ENTRY_SIZE=12,
         GROUP_INFO_ENTRIES=13, GROUP_INFO_OFFSET=14, GROUP_INFO_ENTRY_SIZE=15,
         GROUP_LIST_SIZE=16, GROUP_LIST_OFFSET=17,
         AUTOPOOL_ENTRIES=18, AUTOPOOL_OFFSET=19, AUTOPOOL_ENTRY_SIZE=20,
         PTX_ENTRIES=21, PTX_OFFSET=22, PTX_ENTRY_SIZE=23)

COMPRESSION_NONE, COMPRESSION_ZLIB = 0, 1


def _decompress(buf: bytes) -> bytes:
    if buf[:4] == ZSTD_MAGIC:
        from compression import zstd  # Python >= 3.14 stdlib
        return zstd.decompress(buf)
    try:  # older interpreters / other builds
        import zstandard
        return zstandard.ZstdDecompressor().decompress(buf)
    except ImportError:
        pass
    import zlib
    try:
        return zlib.decompress(buf)
    except zlib.error:
        return zlib.decompress(buf, -zlib.MAX_WBITS)


# --------------------------------------------------------------------------- RSB
# Suffixes that decorate a base name in this bundle, compared **case-insensitively**.
# 460.9 ships 48 assets whose data part is spelled `_Common` while 1087 use `_COMMON`,
# and two of those assets also change the letter case of the stem itself between the
# data and texture parts (`PLANTDOOMBELL_Common` + `PlantDoombell_1536`), which is why
# name lookup (not just suffix stripping) has to ignore case.
BASE_SUFFIXES = ("_common", "_1536", "_768", "_384", "_2048")


def strip_base_suffix(name: str) -> str:
    """`X_Common` / `X_COMMON` / `X_1536` / `X_768` -> `X`; anything else unchanged.

    Pure syntactic helper (no bundle needed) shared by `Subgroup._stem` and the CLI;
    the *semantic* decision -- whether the stem is really a base -- is made by
    `Subgroup.base()` through `RSB.pairs()`.
    """
    low = name.lower()
    for suffix in BASE_SUFFIXES:
        if low.endswith(suffix):
            return name[: -len(suffix)]
    return name


class Subgroup:
    __slots__ = ("index", "name", "offset", "size", "flags", "header_len",
                 "data_offset", "data_csize", "data_dsize", "image_offset",
                 "image_csize", "image_dsize", "entries", "image_id",
                 "info_size", "info_offset", "owner")

    def __init__(self, index: int, buf: bytes):
        self.index = index
        self.owner = None          # set by RSB.subgroups, used by base()'s pairing test
        raw_name = buf[:128].split(b"\0", 1)[0]
        self.name = raw_name.decode("utf-8", "replace")
        vals = struct.unpack_from("<12I", buf, 128)
        (self.offset, self.size, _sid, self.flags, self.header_len,
         self.data_offset, self.data_csize, self.data_dsize, _dsize_b,
         self.image_offset, self.image_csize, self.image_dsize) = vals
        self.entries, self.image_id = struct.unpack_from("<2I", buf, 196)
        self.info_size, self.info_offset = struct.unpack_from("<2I", buf, 204 - 12)

    # -- predicates ---------------------------------------------------------
    @property
    def has_data(self) -> bool:
        return self.data_dsize > 0 or self.data_csize > 0

    @property
    def has_image(self) -> bool:
        return self.image_dsize > 0 or self.image_csize > 0

    @property
    def stream_kind(self) -> str:
        if self.has_data and self.has_image:
            return "both"
        if self.has_data:
            return "data"
        if self.has_image:
            return "image"
        return "empty"

    @property
    def data_compressed(self) -> bool:
        return bool(self.flags & 2)

    @property
    def image_compressed(self) -> bool:
        return bool(self.flags & 1)

    def _stem(self) -> str:
        """`X_Common` / `X_COMMON` / `X_1536` / `X_768` -> `X` (suffix case ignored)."""
        return strip_base_suffix(self.name)

    def base(self) -> str:
        """Canonical base name for this subgroup.

        Suffix stripping ignores case, and a strip is only accepted when the stem
        really is a base: the bundle must hold a data part (`_common`, any case) and
        a texture page (`_1536`/`_768`, any case) for it.  Otherwise the full name is
        kept, so a group that merely *ends* in `_Common` without a page is not
        silently renamed, and a name that would strip to the empty string keeps its
        name.  The pairing test is what the task asked to decide with; the 460.9
        measurement is in docs/reviews/2026-11-26-art-common-bases.md.

        `EffectElementReactionGroup_Common` **does** pair with
        `EffectElementReactionGroup_1536`/`_768`, so it merges into
        `EffectElementReactionGroup`.  That page is PTX format 160, which this tool
        still cannot decode (tracked separately as C62).
        """
        stem = self._stem()
        if not stem or stem == self.name:
            return self.name
        if self.owner is None or self.owner.pairs(stem):
            return stem
        return self.name

    def __repr__(self) -> str:
        return "<%s #%d %s>" % (self.stream_kind, self.index, self.name)


class Ptx:
    __slots__ = ("index", "width", "height", "row_bytes", "format_id")

    def __init__(self, index: int, width: int, height: int, row_bytes: int, format_id: int):
        self.index, self.width, self.height = index, width, height
        self.row_bytes, self.format_id = row_bytes, format_id

    def __repr__(self) -> str:
        return "<PTX #%d %dx%d row=%d fmt=%d>" % (
            self.index, self.width, self.height, self.row_bytes, self.format_id)


class RSB:
    """Reader for the 1BSR v4 resource bundle."""

    def __init__(self, path: str):
        self.path = path
        self._f = open(path, "rb")
        head = self._f.read(112)
        if head[:4] not in (b"1bsr", b"1bsr"[::-1]):
            raise ValueError("not a 1BSR bundle: magic=%r" % head[:4])
        v = struct.unpack_from("<28I", head, 0)
        if v[H["VERSION"]] != 4:
            raise ValueError("unsupported 1BSR version %d" % v[H["VERSION"]])
        self.header = v
        self.header_size = v[H["HEADER_SIZE"]]
        self._subgroups: list[Subgroup] | None = None
        self._ptx: list[Ptx] | None = None
        self._lower: dict[str, list[Subgroup]] | None = None

    # -- tables -------------------------------------------------------------
    @property
    def subgroups(self) -> list[Subgroup]:
        if self._subgroups is None:
            v, size = self.header, self.header[H["SUBGROUP_INFO_ENTRY_SIZE"]]
            self._f.seek(v[H["SUBGROUP_INFO_OFFSET"]])
            blob = self._f.read(v[H["SUBGROUP_INFO_ENTRIES"]] * size)
            self._subgroups = [Subgroup(i, blob[i * size:(i + 1) * size])
                               for i in range(v[H["SUBGROUP_INFO_ENTRIES"]])]
            for sg in self._subgroups:
                sg.owner = self
        return self._subgroups

    @property
    def ptx(self) -> list[Ptx]:
        if self._ptx is None:
            v = self.header
            self._f.seek(v[H["PTX_OFFSET"]])
            n, esize = v[H["PTX_ENTRIES"]], v[H["PTX_ENTRY_SIZE"]]
            blob = self._f.read(n * esize)
            self._ptx = [Ptx(i, *struct.unpack_from("<4I", blob, i * esize)) for i in range(n)]
        return self._ptx

    def by_name(self, name: str) -> Subgroup | None:
        for sg in self.subgroups:
            if sg.name == name:
                return sg
        return None

    # -- base-name resolution (case-insensitive) ----------------------------
    def _index_lower(self) -> dict[str, list[Subgroup]]:
        if self._lower is None:
            self._lower = {}
            for sg in self.subgroups:
                self._lower.setdefault(sg.name.lower(), []).append(sg)
        return self._lower

    def by_name_ci(self, name: str, want_data: bool = False,
                   want_image: bool = False) -> Subgroup | None:
        """Exact name, but ignoring letter case; optionally require a stream kind."""
        for sg in self._index_lower().get(name.lower(), ()):
            if want_data and not sg.has_data:
                continue
            if want_image and not sg.has_image:
                continue
            return sg
        return None

    def find(self, stem: str, suffixes, want_data: bool = False,
             want_image: bool = False) -> Subgroup | None:
        for suffix in suffixes:
            sg = self.by_name_ci(stem + suffix, want_data=want_data, want_image=want_image)
            if sg is not None:
                return sg
        return None

    def pairs(self, stem: str) -> bool:
        """True when `stem` is a real base: a data part *and* a texture page exist."""
        if not stem:
            return False
        data = self.find(stem, ("_common",), want_data=True)
        texture = self.find(stem, ("_1536", "_768"), want_image=True)
        return data is not None and texture is not None

    def parts(self, base: str) -> tuple[Subgroup | None, Subgroup | None]:
        """(data part, texture page) of one base, resolved case-insensitively."""
        return (self.find(base, ("_common",), want_data=True),
                self.find(base, ("_1536", "_768"), want_image=True))

    def extractable_bases(self) -> dict[str, dict]:
        """base -> {base, common, texture, stem}, the set `--all` walks.

        The canonical spelling comes from the **data** part (`PLANTDOOMBELL_Common`
        -> `PLANTDOOMBELL`), so two stems that differ only by case collapse into a
        single base instead of being extracted twice under different directory names.
        """
        out: dict[str, dict] = {}
        for sg in self.subgroups:
            stem = sg._stem()
            if not stem:
                continue
            common, texture = self.parts(stem)
            if common is None or texture is None:
                continue
            canonical = common._stem() or stem
            out.setdefault(canonical, {"base": canonical, "common": common,
                                       "texture": texture, "stem": stem})
        return out

    def subgroups_of(self, base: str) -> list[Subgroup]:
        """Every subgroup whose stem is `base` (case-insensitive), name-sorted."""
        low = base.lower()
        return sorted((sg for sg in self.subgroups if sg._stem().lower() == low),
                      key=lambda s: s.name)

    # -- streams ------------------------------------------------------------
    def _read_at(self, off: int, size: int) -> bytes:
        self._f.seek(off)
        return self._f.read(size)

    def rsg_header(self, sg: Subgroup) -> dict:
        raw = self._read_at(sg.offset, 92)
        if raw[:4] != b"pgsr":
            raise ValueError("%s: RSG magic %r, expected b'pgsr'" % (sg.name, raw[:4]))
        return {k: struct.unpack_from("<I", raw, o)[0] for k, o in RSG.items()}

    def stream(self, sg: Subgroup, kind: str) -> bytes | None:
        """Return the decompressed `data` or `image` payload of one subgroup."""
        hdr = self.rsg_header(sg)
        if kind == "data":
            comp, csize, dsize = sg.data_compressed, sg.data_csize, sg.data_dsize
            off = sg.offset + hdr["DATA_OFF"]
        else:
            comp, csize, dsize = sg.image_compressed, sg.image_csize, sg.image_dsize
            off = sg.offset + hdr["IMG_OFF"]
        if csize == 0 and dsize == 0:
            return None
        if csize == 0:  # uncompressed stream: dsize bytes at off
            return self._read_at(off, dsize)
        raw = self._read_at(off, csize)
        if not comp:
            return raw
        return _decompress(raw)


# ----------------------------------------------------------------- PTX -> RGBA
# Every texture page in this bundle is a grid of 4x4-texel block records.  The
# record layout below is what the measurements in
# docs/reviews/2026-11-20-obb-art.md established:
#
#   format 150 / 151   (1.0 B/texel, idec == width*height)
#       16-byte record = [4-bit alpha, 8 B][ETC1 colour block, 8 B]
#       proof: the alpha half is 0xFF.. for interior texels and near-zero in
#       padding, and its downsampled silhouette matches the PopAnim part list.
#   format 147         (1.5 B/texel, idec == width*height*3/2)
#       24-byte record = [ETC1 colour block, 8 B][8-bit alpha, 16 B]
#
# The colour block is ETC1 with the standard modifier table.  Its two base
# colours reproduce exactly (the 1536 and 768 encodings of the same atlas agree
# block-for-block, median error 0), while the per-texel 2-bit modifier mapping is
# still open: PTX_COLOR_MODIFIERS selects the interpretation.
ETC1_TABLES = ((2, 8), (5, 17), (9, 29), (13, 42), (18, 60), (24, 80), (33, 106), (47, 183))

PTX_LAYOUTS = {147: (24, "etc1_colour + 8-bit alpha, 1.5 B/texel"),
               150: (16, "etc1_colour + 4-bit alpha, 1.0 B/texel"),
               151: (16, "etc1_colour + 4-bit alpha, 1.0 B/texel")}

# ASTC LDR pages: the byte budget pins the block shape exactly (16 B per block).
#   fmt 161: 16 B / 25 texels = 0.640 B/texel  -> 5x5
#   fmt 162: 16 B / 36 texels = 0.444 B/texel  -> 6x6
# Both were confirmed by decoding a page and recovering the atlas art (see
# docs/reviews/2026-11-24-astc.md); the ids are PopStudio's PTX format numbers.
ASTC_BLOCKS = {161: (5, 5), 162: (6, 6)}

# How many bytes one texel costs, per format id.  Every entry is pinned by a real page
# whose stream length is an exact multiple of it, never by a guess:
#   fmt   0 : uncompressed 32-bit texels                    -> 4 B/texel
#   fmt 147 : 4x4 record of 24 B (ETC1 colour + 8-bit alpha) -> 1.5 B/texel
#   fmt 150 : 4x4 record of 16 B (4-bit alpha + ETC1 colour) -> 1.0 B/texel
#   fmt 151 : same as 150                                    -> 1.0 B/texel
#   fmt 160 : one 8-bit value per texel                      -> 1.0 B/texel
#   fmt 161 : ASTC LDR 5x5, 16 B per block                   -> 0.64 B/texel
#   fmt 162 : ASTC LDR 6x6, 16 B per block                   -> 0.444 B/texel
PTX_TEXEL_BYTES = {0: 4.0, 147: 1.5, 150: 1.0, 151: 1.0, 160: 1.0,
                   161: 16.0 / 25.0, 162: 16.0 / 36.0}

# fmt -> (block width, block height, record bytes) for the block-compressed formats.
PTX_BLOCK = {147: (4, 4, 24), 150: (4, 4, 16), 151: (4, 4, 16),
             161: (5, 5, 16), 162: (6, 6, 16)}


def infer_ptx_dims(fmt: int, stream_len: int, declared_w: int,
                   declared_h: int) -> tuple[int, int]:
    """Which page size a stream of ``stream_len`` bytes really holds for ``fmt``.

    The declared size in ``PTX_INFO`` is normally right, but format 160 exposes the
    case where it is not usable on its own: the stream is one byte per texel, so a page
    that claims 2048x2048 must be checked against the byte budget instead of trusted.
    Raises ``ValueError`` for a combination that cannot hold a whole page.
    """
    if stream_len <= 0:
        raise ValueError("empty image stream for format %d" % fmt)
    if fmt in PTX_BLOCK:
        bw, bh, rec = PTX_BLOCK[fmt]
        if declared_w <= 0 or declared_h <= 0:
            raise ValueError("format %d: declared page %dx%d is empty"
                             % (fmt, declared_w, declared_h))
        if declared_w % bw or declared_h % bh:
            raise ValueError("format %d: page %dx%d is not a multiple of the %dx%d grid"
                             % (fmt, declared_w, declared_h, bw, bh))
        page = (declared_w // bw) * (declared_h // bh) * rec
        if page <= 0 or stream_len % page:
            raise ValueError("format %d: %d B is not a whole number of %d B pages (%dx%d)"
                             % (fmt, stream_len, page, declared_w, declared_h))
        return declared_w, declared_h
    per = PTX_TEXEL_BYTES.get(fmt)
    if per is None:
        raise ValueError("unsupported pixel format id %d" % fmt)
    texels = stream_len / per
    if texels != int(texels):
        raise ValueError("format %d: %d B is not a whole number of %.3f B texels"
                         % (fmt, stream_len, per))
    texels = int(texels)
    if declared_w > 0 and declared_h > 0 and declared_w * declared_h == texels:
        return declared_w, declared_h
    side = int(round(texels ** 0.5))
    if side > 0 and side * side == texels:
        return side, side
    raise ValueError("format %d: %d B = %d texels matches neither the declared %dx%d nor "
                     "any square page" % (fmt, stream_len, texels, declared_w, declared_h))


def ptx_pixels_dims(ptx: Ptx, payload: bytes) -> tuple[int, int]:
    """Size of the RGBA image :func:`ptx_decode` returns for this page."""
    if ptx.format_id == 160:
        w, h = infer_ptx_dims(160, len(payload), ptx.width, ptx.height)
        return max(1, w // 2), max(1, h // 2)
    return ptx.width, ptx.height


def _ptx_decode_fmt160(payload: bytes, ptx: Ptx) -> tuple[bytes, list[str]]:
    """format 160 -> greyscale RGBA; the colour channels are not recovered.

    The byte budget settles the container: every format 160 page in the OBB satisfies
    ``len(stream) == width * height``, so a texel costs exactly one byte.  The RGBA8
    branch that used to run here demanded four bytes per texel and therefore always
    failed (``RGBA8 payload 4194304 B < 16777216 B``).

    Read as a plain 8-bit plane the stream gives a 16-px vertical comb, and the four byte
    phases of each 4-byte group are near-identical (pairwise correlation +0.81..+0.94,
    49..83% of bytes equal), so the stream is not four interleaved channels either.  Only
    the fourth phase (``payload[3::4]``) forms a picture: at a quarter of the declared
    texel density the element-reaction rings, ellipses and star bursts are legible.  What
    the other three phases carry is still open, so the page ships as an 8-bit intensity
    map and ``meta.json`` records the limitation.
    """
    w, h = infer_ptx_dims(160, len(payload), ptx.width, ptx.height)
    qw, qh = max(1, w // 2), max(1, h // 2)
    vals = payload[3::4]
    if len(vals) < qw * qh:
        raise ValueError("format 160: %d B cannot fill %dx%d at quarter texel density"
                         % (len(payload), qw, qh))
    vals = vals[: qw * qh]
    rgba = bytearray(len(vals) * 4)
    rgba[0::4] = vals
    rgba[1::4] = vals
    rgba[2::4] = vals
    rgba[3::4] = b"\xff" * len(vals)
    warnings = ["format 160 is an 8-bit plane (stream == width*height), not RGBA8: shipped "
                "as a greyscale intensity map at %dx%d from byte phase 3. The colour "
                "channels were not recovered -- see "
                "docs/reviews/2026-11-26-art-fmt160.md" % (qw, qh)]
    return bytes(rgba), warnings



def ptx_format_info(fmt: int) -> tuple[int | None, str]:
    """record size in bytes (None when unknown) + human note."""
    if fmt in PTX_LAYOUTS:
        return PTX_LAYOUTS[fmt]
    if fmt in ASTC_BLOCKS:
        bw, bh = ASTC_BLOCKS[fmt]
        return 16, "astc LDR %dx%d blocks, 16 B/block, %.3f B/texel" % (
            bw, bh, 16.0 / (bw * bh))
    if fmt == 160:
        return 1, "8-bit plane, 1.0 B/texel (greyscale only, colour unresolved)"
    return None, "unsupported pixel format id %d" % fmt


def _expand5(v: int) -> int:
    v = 0 if v < 0 else (31 if v > 31 else v)
    return (v << 3) | (v >> 2)


def _etc1_pixels(temp: int, modifiers: bool = True) -> list[tuple[int, int, int]]:
    """One 8-byte ETC1 block (big-endian) -> 16 (r, g, b) in row-major order."""
    diff = (temp >> 33) & 1
    flip = (temp >> 32) & 1
    if diff:
        r, g, b = (temp >> 59) & 0x1F, (temp >> 51) & 0x1F, (temp >> 43) & 0x1F
        dr = ((temp >> 56) & 7) - (8 if ((temp >> 56) & 4) else 0)
        dg = ((temp >> 48) & 7) - (8 if ((temp >> 48) & 4) else 0)
        db = ((temp >> 40) & 7) - (8 if ((temp >> 40) & 4) else 0)
        c1 = (_expand5(r), _expand5(g), _expand5(b))
        c2 = (_expand5(r + dr), _expand5(g + dg), _expand5(b + db))
    else:
        c1 = (((temp >> 60) & 0xF) * 17, ((temp >> 52) & 0xF) * 17, ((temp >> 44) & 0xF) * 17)
        c2 = (((temp >> 56) & 0xF) * 17, ((temp >> 48) & 0xF) * 17, ((temp >> 40) & 0xF) * 17)
    t1 = (temp >> 37) & 7
    t2 = (temp >> 34) & 7
    out = []
    for i in range(4):
        for j in range(4):
            use1 = (flip and i < 2) or ((not flip) and j < 2)
            base = c1 if use1 else c2
            if not modifiers:
                out.append(base)
                continue
            a, b = ETC1_TABLES[t1 if use1 else t2]
            bit = (j << 2) | i                      # PopStudio's per-texel order
            val = (temp >> bit) & 1
            neg = (temp >> (bit + 16)) & 1
            add = (a if val == 0 else b) * (-1 if neg else 1)
            out.append((max(0, min(255, base[0] + add)),
                        max(0, min(255, base[1] + add)),
                        max(0, min(255, base[2] + add))))
    return out


def _ptx_decode_numpy(payload: bytes, ptx: Ptx, modifiers: bool = True) -> tuple[bytes, list[str]]:
    """Vectorised equivalent of the scalar block loop below (~30x faster).

    Same layout rules: fmt 150/151 = 16 B records (8 B 4-bit alpha, then 8 B ETC1
    colour), fmt 147 = 24 B records (8 B ETC1 colour, then 16 B 8-bit alpha).
    """
    import numpy as np

    warnings: list[str] = []
    rec, note = ptx_format_info(ptx.format_id)
    w, h = ptx.width, ptx.height
    if w % 4 or h % 4:
        raise ValueError("page %dx%d is not a multiple of the 4x4 block grid" % (w, h))
    blocks = (w // 4) * (h // 4)
    need = blocks * rec
    if len(payload) < need:
        raise ValueError("image payload %d B < %d blocks * %d B = %d B (%dx%d, %s)"
                         % (len(payload), blocks, rec, need, w, h, note))
    if len(payload) > need:
        warnings.append("image payload carries %d trailing bytes beyond the %d block "
                        "records (4 KiB alignment padding)" % (len(payload) - need, blocks))
    if not modifiers:
        warnings.append("colour modifiers disabled: every texel shows its 4x4 "
                        "sub-block base colour")

    buf = np.frombuffer(payload, dtype=np.uint8, count=need).reshape(blocks, rec)
    if rec == 16:
        alpha_bytes, colour = buf[:, 0:8], buf[:, 8:16]
    else:
        colour, alpha_bytes = buf[:, 0:8], buf[:, 8:24]
    temp = np.ascontiguousarray(colour).view(">u8").reshape(-1).astype(np.uint64)
    u = np.uint64

    def field(shift, mask):
        return ((temp >> u(shift)) & u(mask)).astype(np.int64)

    diff = field(33, 1).astype(bool)
    flip = field(32, 1).astype(bool)
    t1 = field(37, 7)
    t2 = field(34, 7)

    r5, g5, b5 = field(59, 0x1F), field(51, 0x1F), field(43, 0x1F)
    dr, dg, db = field(56, 7), field(48, 7), field(40, 7)
    dr = np.where(dr & 4, dr - 8, dr)
    dg = np.where(dg & 4, dg - 8, dg)
    db = np.where(db & 4, db - 8, db)

    def expand5(v):
        v = np.clip(v, 0, 31)
        return (v << 3) | (v >> 2)

    # diff mode pair
    d1 = (expand5(r5), expand5(g5), expand5(b5))
    d2 = (expand5(r5 + dr), expand5(g5 + dg), expand5(b5 + db))
    # individual mode pair
    i1 = (field(60, 0xF) * 17, field(52, 0xF) * 17, field(44, 0xF) * 17)
    i2 = (field(56, 0xF) * 17, field(48, 0xF) * 17, field(40, 0xF) * 17)
    c1 = tuple(np.where(diff, d1[c], i1[c]) for c in range(3))
    c2 = tuple(np.where(diff, d2[c], i2[c]) for c in range(3))

    tables = np.array(ETC1_TABLES, dtype=np.int16)          # (8, 2)
    rgb = np.empty((blocks, 16, 3), dtype=np.int16)
    for i in range(4):
        for j in range(4):
            k = (i << 2) | j
            use1 = np.where(flip, i < 2, j < 2)
            base = [np.where(use1, c1[c], c2[c]) for c in range(3)]
            if modifiers:
                bit, nbit = (j << 2) | i, ((j << 2) | i) + 16
                val = ((temp >> u(bit)) & u(1)).astype(bool)
                neg = ((temp >> u(nbit)) & u(1)).astype(bool)
                tab = np.where(use1, t1, t2)
                lo = tables[tab, 0].astype(np.int64)
                hi = tables[tab, 1].astype(np.int64)
                add = np.where(val, hi, lo) * np.where(neg, -1, 1)
                base = [b + add for b in base]
            for c in range(3):
                rgb[:, k, c] = np.clip(base[c], 0, 255)

    alpha = np.empty((blocks, 16), dtype=np.uint8)
    for k in range(16):
        i, j = k >> 2, k & 3
        kn = (j << 2) | i          # the alpha plane is transposed vs the colour plane
        if rec == 16:
            byte = alpha_bytes[:, kn >> 1].astype(np.uint8)
            nib = np.where((kn & 1) == 0, byte >> 4, byte & 0xF).astype(np.uint8)
            alpha[:, k] = nib * 17
        else:
            alpha[:, k] = alpha_bytes[:, kn]

    bh, bw = h // 4, w // 4
    page = np.empty((bh, bw, 4, 4, 4), dtype=np.uint8)
    page[..., :3] = rgb.reshape(bh, bw, 4, 4, 3).astype(np.uint8)
    page[..., 3] = alpha.reshape(bh, bw, 4, 4)
    return page.transpose(0, 2, 1, 3, 4).reshape(h, w, 4).tobytes(), warnings


def _ptx_decode_astc(payload: bytes, ptx: Ptx) -> tuple[bytes, list[str]]:
    """ASTC LDR page (fmt 161/162) -> RGBA8.

    The blocks themselves are decoded by `texture2ddecoder` (the same basis_universal
    ASTC core the engines use); this wrapper only does the arithmetic that the PTX
    container needs: how many 16 B blocks the page holds, dropping the 4 KiB padding,
    and turning the library's BGRA output into RGBA.  Doing the block walk here keeps
    the tool honest about the layout instead of guessing a texture size.
    """
    warnings: list[str] = []
    bw, bh = ASTC_BLOCKS[ptx.format_id]
    w, h = ptx.width, ptx.height
    blocks = ((w + bw - 1) // bw) * ((h + bh - 1) // bh)
    need = blocks * 16
    if len(payload) < need:
        raise ValueError("ASTC payload %d B < %d blocks * 16 B = %d B (%dx%d, format %d)"
                         % (len(payload), blocks, need, w, h, ptx.format_id))
    if len(payload) > need:
        warnings.append("image payload carries %d trailing bytes beyond the %d ASTC blocks "
                        "(4 KiB alignment padding)" % (len(payload) - need, blocks))
    try:
        import texture2ddecoder                      # optional dependency, pip install
    except ImportError as exc:                       # pragma: no cover - env dependent
        raise ValueError("ASTC page needs the optional `texture2ddecoder` package "
                         "(python -m pip install texture2ddecoder); import failed: %s"
                         % exc) from exc
    raw = texture2ddecoder.decode_astc(payload[:need], w, h, bw, bh)
    if len(raw) != w * h * 4:
        raise ValueError("ASTC decoder returned %d bytes, expected %d (%dx%d)"
                         % (len(raw), w * h * 4, w, h))
    rgba = bytearray(raw)
    # The library hands back BGRA; the PTX pages want RGBA.
    rgba[0::4], rgba[2::4] = raw[2::4], raw[0::4]
    warnings.append("ASTC LDR %dx%d decoded by texture2ddecoder, BGRA->RGBA swapped" % (bw, bh))
    return bytes(rgba), warnings


def ptx_decode(payload: bytes, ptx: Ptx, modifiers: bool = True) -> tuple[bytes, list[str]]:
    """Decode a texture page to RGBA8.  Returns (rgba, warnings)."""
    warnings: list[str] = []
    w, h = ptx.width, ptx.height
    if ptx.format_id == 0:               # plain 32-bit texels, no block compression
        need = w * h * 4
        if len(payload) < need:
            raise ValueError("RGBA8 payload %d B < %d B (%dx%d, format %d)"
                             % (len(payload), need, w, h, ptx.format_id))
        warnings.append("format %d carries uncompressed 32-bit texels; channel order "
                        "assumed R,G,B,A" % ptx.format_id)
        return bytes(payload[:need]), warnings
    if ptx.format_id == 160:             # one 8-bit value per texel, greyscale only
        return _ptx_decode_fmt160(payload, ptx)
    if ptx.format_id in PTX_LAYOUTS:
        return _ptx_decode_numpy(payload, ptx, modifiers)
    if ptx.format_id in ASTC_BLOCKS:
        if not modifiers:
            warnings.append("--flat has no ASTC equivalent: per-texel weights are part of "
                            "the block, so full colour is decoded instead")
        return _ptx_decode_astc(payload, ptx)
    rec, note = ptx_format_info(ptx.format_id)
    if rec is None:
        raise ValueError(note)
    w, h = ptx.width, ptx.height
    if w % 4 or h % 4:
        raise ValueError("page %dx%d is not a multiple of the 4x4 block grid" % (w, h))
    blocks = (w // 4) * (h // 4)
    need = blocks * rec
    if len(payload) < need:
        raise ValueError("image payload %d B < %d blocks * %d B = %d B (%dx%d, %s)"
                         % (len(payload), blocks, rec, need, w, h, note))
    if len(payload) > need:
        warnings.append("image payload carries %d trailing bytes beyond the %d block "
                        "records (4 KiB alignment padding)" % (len(payload) - need, blocks))
    if not modifiers:
        warnings.append("colour modifiers disabled: every texel shows its 4x4 "
                        "sub-block base colour")
    out = bytearray(w * h * 4)
    pos = 0
    stride = w * 4
    for by in range(h // 4):
        for bx in range(w // 4):
            rec_bytes = payload[pos:pos + rec]
            pos += rec
            if rec == 16:
                alpha_bytes, colour = rec_bytes[0:8], rec_bytes[8:16]
            else:
                colour, alpha_bytes = rec_bytes[0:8], rec_bytes[8:16]
            px = _etc1_pixels(int.from_bytes(colour, "big"), modifiers)
            for i in range(4):
                row = bytearray(16)
                for j in range(4):
                    k = (j << 2) | i
                    if rec == 16:
                        byte = alpha_bytes[k >> 1]
                        a = (byte >> 4) if (k & 1) == 0 else (byte & 0xF)
                        a *= 17
                    else:
                        a = alpha_bytes[k] if k < len(alpha_bytes) else 255
                    r, g, b = px[(i << 2) | j]
                    o = j * 4
                    row[o] = r
                    row[o + 1] = g
                    row[o + 2] = b
                    row[o + 3] = a
                start = (by * 4 + i) * stride + bx * 16
                out[start:start + 16] = row
    return bytes(out), warnings


# ------------------------------------------------------- decode sanity / placeholder
# The ETC-family pages (fmt 147 = ETC1 + A8, fmt 150/151 = ETC1 + 4-bit alpha) do not
# all decode to real artwork.  fmt 147 pages measure 0.07-0.11 on the noise metric
# below (same band as legacy hand-made art, 0.04-0.18), while fmt 150 pages measure
# 0.45-0.58 no matter which of the tested 16-byte layouts is used -- see
# docs/reviews/2026-11-29-pirate-firebreather.md for the full rejection table.
# Shipping that decode would hand the renderer rainbow snow, so a page above the
# threshold is written as an alpha-only neutral placeholder and flagged
# `unsupported` instead of pretending the colours were recovered.
NOISY_PAGE_THRESHOLD = 0.30
# Formats that blank by default.  fmt 147 pages are only flagged: 670 of them decode
# inside the clean band and the 82 noisy ones may be genuinely high-frequency art
# (smoke, fog), so they keep their decode until each is eyeballed -- the kept list is
# in docs/reviews/2026-11-29-pirate-firebreather.md (appendix C).
PLACEHOLDER_FORMATS = (150, 160)
NOISE_STEP = 48                  # summed |dRGB| of two adjacent pixels that counts as noise


def page_noise_fraction(rgba: bytes, w: int, h: int) -> float:
    """Fraction of opaque horizontal neighbour pairs whose summed |dRGB| > NOISE_STEP.

    Calibration: hand-made legacy art scores 0.04-0.18, a correctly decoded ETC1 page
    (fmt 147) 0.07-0.11, and the broken fmt 150 pages 0.45-0.58.  Returns 0.0 for a
    page with too few opaque pixels to judge.
    """
    import numpy as np

    page = np.frombuffer(rgba, dtype=np.uint8, count=w * h * 4).reshape(h, w, 4)
    opaque = page[:, :, 3] > 128
    if opaque.sum() < 256:
        return 0.0
    step = np.abs(np.diff(page[:, :, :3].astype(np.int16), axis=1)).sum(axis=2)
    pairs = opaque[:, 1:] & opaque[:, :-1]
    if pairs.sum() < 256:
        return 0.0
    return float((step[pairs] > NOISE_STEP).mean())


def blank_page(rgba: bytes) -> bytes:
    """Fully transparent page of the same length: the "no artwork" answer.

    A silhouette placeholder is not usable here because the alpha channel comes from
    the same unresolved 8-byte layout, so a broken page blanks to 255 everywhere and
    the silhouette is a solid slab covering the board.  All-zero RGBA keeps the page
    size and the atlas rects valid, draws nothing, and stays countable: `meta.json`
    records `color_fidelity: unsupported ...` plus `placeholderTint: null`, and
    `--art-audit` prints how many pages are blanked.  Re-running the extractor once the
    format is solved restores the artwork without touching any UI code.
    """
    return bytes(len(rgba))


def write_png(path: str, rgba: bytes, w: int, h: int) -> None:
    from PIL import Image
    Image.frombytes("RGBA", (w, h), rgba).save(path)


def stretch_preview(rgba: bytes) -> bytes:
    """Re-render an 8-bit intensity page with the intensity in *both* colour and alpha.

    The format 160 pages arrive as a flat field whose structure is carried by 1-2 px wide
    marks: as opaque greyscale (``texture.png``) that reads as a comb, because nearly every
    mark sits next to a saturated neighbour.  Duplicating the intensity into the alpha
    channel makes the coverage composite against white, which is how the rings, ellipses
    and star bursts become legible (``texture_alpha.png``).  No value is invented: both
    files are the same byte plane.
    """
    import numpy as np

    a = np.frombuffer(rgba, dtype=np.uint8).reshape(-1, 4).copy()
    a[:, 3] = a[:, 0]
    return a.tobytes()


# --------------------------------------------------------------------- PAM decode
class _R:
    __slots__ = ("b", "p")

    def __init__(self, b: bytes):
        self.b, self.p = b, 0

    def u8(self):
        v = self.b[self.p]; self.p += 1; return v

    def u16(self):
        v = struct.unpack_from("<H", self.b, self.p)[0]; self.p += 2; return v

    def i16(self):
        v = struct.unpack_from("<h", self.b, self.p)[0]; self.p += 2; return v

    def i32(self):
        v = struct.unpack_from("<i", self.b, self.p)[0]; self.p += 4; return v

    def u32(self):
        v = struct.unpack_from("<I", self.b, self.p)[0]; self.p += 4; return v

    def text(self):
        n = self.u16()
        v = self.b[self.p:self.p + n].decode("utf-8", "replace"); self.p += n
        return v


REMOVES, ADDS, MOVES, FRAME_NAME, STOP, COMMANDS = 1, 2, 4, 8, 16, 32


def _read_frame(r: _R, ver: int) -> dict:
    flags = r.u8()
    fr = {"flags": flags, "label": None, "stop": bool(flags & STOP),
          "remove": [], "adds": [], "moves": [], "commands": []}
    if flags & REMOVES:
        c = r.u8()
        if c == 255:
            c = r.u16()
        for _ in range(c):
            i = r.u16() & 2047
            fr["remove"].append(r.i32() if i == 2047 else i)
    if flags & ADDS:
        c = r.u8()
        if c == 255:
            c = r.u16()
        for _ in range(c):
            num = r.u16()
            i = num & 2047
            if i == 2047:
                i = r.i32()
            res = r.u8()
            if ver >= 6 and res == 255:
                res = r.u16()
            preload = r.i16() if (num & 8192) else 0
            name = r.text() if (num & 4096) else None
            scale = r.i32() / 65536.0 if (num & 2048) else 1.0
            fr["adds"].append({"index": i, "resource": res, "sprite": bool(num & 32768),
                               "additive": bool(num & 16384), "preload": preload,
                               "name": name, "time_scale": scale})
    if flags & MOVES:
        c = r.u8()
        if c == 255:
            c = r.u16()
        for _ in range(c):
            num = r.u16()
            i = num & 1023
            if i == 1023:
                i = r.i32()
            mv = {"index": i, "matrix": None, "x": 0.0, "y": 0.0,
                  "rect": None, "color": None, "frame": None}
            if num & MOVE_MATRIX:  # 4096
                a = r.i32() / 65536.0
                c2 = r.i32() / 65536.0
                b = r.i32() / 65536.0
                d = r.i32() / 65536.0
                mv["matrix"] = [a, b, c2, d]
            elif num & MOVE_ROTATE:  # 16384
                mv["matrix"] = [r.i16() / 1000.0]
            if num & MOVE_LONG_COORDS:  # 2048
                mv["x"], mv["y"] = r.i32() / 20.0, r.i32() / 20.0
            else:
                mv["x"], mv["y"] = r.i16() / 20.0, r.i16() / 20.0
            if num & MOVE_SRC_RECT:   # 32768
                mv["rect"] = [r.i16() / 20.0 for _ in range(4)]
            if num & MOVE_COLOR:      # 8192
                mv["color"] = [r.u8() for _ in range(4)]
            if num & MOVE_ANIM_FRAME_NUM:  # 1024
                mv["frame"] = r.i16()
            fr["moves"].append(mv)
    if flags & FRAME_NAME:
        fr["label"] = r.text()
    if flags & COMMANDS:
        c = r.u8()
        for _ in range(c):
            fr["commands"].append([r.text(), r.text()])
    return fr


def _read_track(r: _R, ver: int) -> dict:
    start = r.p
    name = r.text() if ver >= 4 else None
    reserved = r.text() if ver >= 6 else None
    fps = r.i32() / 65536.0 if ver >= 4 else None
    nframes = r.u16()
    work_area = [r.i16(), r.i16()] if ver >= 5 else None
    frames = []
    for _ in range(nframes):
        foff = r.p
        fr = _read_frame(r, ver)
        fr["offset"] = foff
        fr["size"] = r.p - foff
        frames.append(fr)
    return {"offset": start, "size": r.p - start, "name": name, "reserved": reserved,
            "frame_rate": fps, "work_area": work_area, "frames": frames}


def decode_pam(b: bytes) -> dict:
    """Decode a PopAnim package (layout verified against pam-codec v6)."""
    r = _R(b)
    magic = r.u32()
    if magic != PAM_MAGIC:
        raise ValueError("not a PopAnim package: magic=%#x" % magic)
    ver = r.u32()
    if not 1 <= ver <= 6:
        raise ValueError("unsupported PopAnim version %d" % ver)
    frame_rate = r.u8()
    position = [r.i16() / 20.0, r.i16() / 20.0]
    size = [r.u16() / 20.0, r.u16() / 20.0]
    images = []
    for _ in range(r.u16()):
        name = r.text()
        w = h = None
        transform = None
        if ver >= 4:
            w, h = r.i16(), r.i16()
        if ver == 1:
            transform = [r.i16() / 1000.0, r.i16() / 20.0, r.i16() / 20.0]
        else:
            t = [0.0] * 6
            t[0] = r.i32() / 1310720.0
            t[2] = r.i32() / 1310720.0
            t[1] = r.i32() / 1310720.0
            t[3] = r.i32() / 1310720.0
            t[4] = r.i16() / 20.0
            t[5] = r.i16() / 20.0
            transform = t
        images.append({"name": name, "width": w, "height": h, "transform": transform})
    tracks = [_read_track(r, ver) for _ in range(r.u16())]
    has_main = True if ver <= 3 else r.u8() != 0
    main = _read_track(r, ver) if has_main else None
    return {"version": ver, "frame_rate": frame_rate, "position": position,
            "size": size, "images": images, "tracks": tracks, "main": main,
            "consumed": r.p, "stream_len": len(b)}


# ------------------------------------------------------- atlas rects from pixels
def _sat(a):
    """Summed-area table with a zero border, so window sums are 4 lookups."""
    import numpy as np
    return np.pad(a.cumsum(0).cumsum(1), ((1, 0), (1, 0)))


def match_rects(rgba: bytes, page_w: int, page_h: int, images: list[dict]):
    """Locate every PopAnim part on the packed page.

    PopAnim itself stores no atlas rectangles -- on device each part is its own
    texture file.  This build packs the parts into one page, so the rectangles
    are recovered from the decoded alpha channel: slide an iw x ih window and
    keep the densest placement that no larger part has claimed yet.
    """
    import numpy as np
    alpha = np.frombuffer(rgba, dtype=np.uint8)[3::4].reshape(page_h, page_w)
    alpha = alpha.astype(np.float32)
    sat_s = _sat(alpha)
    sat_o = _sat((alpha > 127).astype(np.float32))
    placed: list[tuple[int, int, int, int]] = []
    rects: dict[int, dict] = {}
    order = sorted(range(len(images)),
                   key=lambda i: -(images[i]["width"] or 0) * (images[i]["height"] or 0))
    for idx in order:
        iw, ih = images[idx]["width"], images[idx]["height"]
        if not iw or not ih or iw > page_w or ih > page_h:
            continue
        # mean alpha and opaque fraction of every iw x ih window
        s = (sat_s[ih:, iw:] - sat_s[:-ih, iw:] - sat_s[ih:, :-iw] + sat_s[:-ih, :-iw])
        o = (sat_o[ih:, iw:] - sat_o[:-ih, iw:] - sat_o[ih:, :-iw] + sat_o[:-ih, :-iw])
        score = o * 1000.0 + s
        if placed:
            # a window is free when it overlaps no rectangle claimed so far; marking
            # that in position space costs one slice per placed rect instead of a
            # fresh summed-area table per image
            rows, cols = page_h - ih + 1, page_w - iw + 1
            blocked = np.zeros((rows, cols), dtype=bool)
            for rx, ry, rw, rh in placed:
                y0, y1 = max(0, ry - ih + 1), min(rows, ry + rh)
                x0, x1 = max(0, rx - iw + 1), min(cols, rx + rw)
                if y0 < y1 and x0 < x1:
                    blocked[y0:y1, x0:x1] = True
            score = np.where(blocked, -np.inf, score)
        y, x = np.unravel_index(int(np.argmax(score)), score.shape)
        if not np.isfinite(score[y, x]):
            continue
        rects[idx] = {"x": int(x), "y": int(y), "width": iw, "height": ih}
        placed.append((int(x), int(y), iw, ih))
    return rects


# --------------------------------------------------------------- DragonBones out
def display_name(image_name: str) -> str:
    """`slot|IMAGE_FOO` -> `IMAGE_FOO` (pam_viewer does the same)."""
    return image_name.split("|", 1)[1] if "|" in image_name else image_name


def build_dragonbones(pam: dict, rects: dict[int, dict], page: tuple[int, int],
                      texture_name: str, key: str) -> tuple[dict, dict]:
    page_w, page_h = page
    images = pam["images"]
    fps = pam["frame_rate"] or 30

    subtextures, slots, displays = [], [], []
    slot_of_resource: dict[int, str] = {}
    for i, im in enumerate(images):
        rect = rects.get(i)
        dn = display_name(im["name"])
        if rect is None:
            continue
        slot_of_resource[i] = dn
        subtextures.append({"name": dn, "x": rect["x"], "y": rect["y"],
                            "width": rect["width"], "height": rect["height"],
                            "frameX": 0, "frameY": 0,
                            "frameWidth": rect["width"], "frameHeight": rect["height"]})
        slots.append({"name": dn, "parent": "root", "displayIndex": 0})
        tr = im["transform"] or [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]
        displays.append({"name": dn, "transform": {"x": 0.0, "y": 0.0,
                                                   "skX": 0.0, "skY": 0.0,
                                                   "scX": round(tr[0], 5), "scY": round(tr[3], 5)}})

    animations = []
    for track in (pam["tracks"] + ([pam["main"]] if pam["main"] else [])):
        frames = track["frames"]
        if not frames:
            continue
        anim_name = track["name"] or "idle"
        if not track["name"]:
            # the main sprite is unnamed; PopAnim labels its first frame with the
            # state name ("idle", "plantfood", ...), so prefer that
            labels = [f["label"] for f in frames if f["label"]]
            if labels:
                anim_name = labels[0]
        state: dict[int, dict] = {}
        timelines: dict[str, list[dict]] = {}
        for fi, frame in enumerate(frames):
            for obj in frame["remove"]:
                state.pop(obj, None)
            for add in frame["adds"]:
                state[add["index"]] = {"resource": add["resource"], "x": 0.0, "y": 0.0,
                                       "scX": 1.0, "scY": 1.0, "skX": 0.0, "skY": 0.0}
            for mv in frame["moves"]:
                cur = state.setdefault(mv["index"], {"resource": None, "x": 0.0, "y": 0.0,
                                                     "scX": 1.0, "scY": 1.0, "skX": 0.0, "skY": 0.0})
                cur["x"], cur["y"] = round(mv["x"], 4), round(mv["y"], 4)
                m = mv["matrix"]
                if m and len(m) == 4:
                    cur["scX"], cur["skX"], cur["skY"], cur["scY"] = [round(v, 5) for v in m]
                elif m and len(m) == 1:
                    cur["skX"] = cur["skY"] = round(m[0], 5)
            if (frame["moves"] or frame["adds"] or frame["remove"]):
                for obj, st in state.items():
                    res = st["resource"]
                    slot = slot_of_resource.get(res) if res is not None else None
                    if slot is None:
                        continue
                    timelines.setdefault(slot, []).append({
                        "duration": 1,
                        "tweenEasing": 0,
                        "transform": {k: st[k] for k in ("x", "y", "scX", "scY", "skX", "skY")}})
        if not timelines:
            continue
        animations.append({
            "name": anim_name,
            "duration": max(1, len(frames)),
            "playTimes": 0,
            "frameRate": int(round(track["frame_rate"] or fps)),
            "slot": [{"name": name, "frame": fr} for name, fr in timelines.items()],
        })

    armature = {
        "type": "Armature",
        "frameRate": int(fps),
        "name": key,
        "aabb": {"x": 0.0, "y": 0.0, "width": page_w, "height": page_h},
        "bone": [{"name": "root"}],
        "slot": slots,
        "skin": [{"name": "", "slot": [{"name": dn, "display": [d]}
                                      for dn, d in zip(slot_of_resource.values(), displays)]}],
        "animation": animations,
    }
    skeleton = {
        "frameRate": int(fps),
        "name": key,
        "version": "5.5",
        "compatibleVersion": "5.5",
        "armature": [armature],
    }
    atlas = {"name": key, "imagePath": texture_name,
             "width": page_w, "height": page_h, "SubTexture": subtextures}
    return skeleton, atlas


# ---------------------------------------------------------------------- pipeline
def resolve(out_root: str, key: str) -> tuple[str, str]:
    safe = key.replace("/", "_").replace("\\", "_")
    return safe, os.path.join(out_root, safe)


def extract_one(rsb: RSB, base: str, out_root: str, verbose: bool = True,
                modifiers: bool = True, placeholder: bool = False) -> dict:
    t0 = time.time()
    common, hi = rsb.parts(base)
    warnings: list[str] = []
    if common is None:
        raise LookupError("no %s_COMMON / %s_Common subgroup" % (base, base))
    if hi is None:
        raise LookupError("no %s_1536/_768 texture subgroup" % base)

    data = rsb.stream(common, "data")
    if data is None:
        raise ValueError("%s has no data stream" % common.name)
    pam = decode_pam(data)

    payload = rsb.stream(hi, "image")
    if payload is None:
        raise ValueError("%s has no image stream" % hi.name)
    ptx = rsb.ptx[hi.image_id]
    rgba, w1 = ptx_decode(payload, ptx, modifiers=modifiers)
    warnings += w1
    page_w, page_h = ptx_pixels_dims(ptx, payload)

    page = (page_w, page_h)
    noise = page_noise_fraction(rgba, page_w, page_h)
    unsupported_colour = ptx.format_id in (147, 150, 151) and noise > NOISY_PAGE_THRESHOLD
    if ptx.format_id == 160 and placeholder:
        # The intensity map is legible but the colour channels are unresolved, so the
        # placeholder keeps the silhouette (intensity -> alpha) instead of a flat slab.
        unsupported_colour = True
    if unsupported_colour:
        warnings.append(
            "format %d colour layout is not recovered (noise fraction %.3f > %.2f): the "
            "decoded page is not usable as artwork -- see "
            "docs/reviews/2026-11-29-pirate-firebreather.md"
            % (ptx.format_id, noise, NOISY_PAGE_THRESHOLD))
        if placeholder and ptx.format_id in PLACEHOLDER_FORMATS:
            warnings.append("--unsupported-placeholder: texture.png is fully transparent "
                            "(blank_page) instead of that decode")
        elif ptx.format_id not in PLACEHOLDER_FORMATS:
            warnings.append("format %d keeps its decode: this format is on the "
                            "eyeball-first list (PLACEHOLDER_FORMATS in tools/obb_art.py)"
                            % ptx.format_id)
    rects = match_rects(rgba, page_w, page_h, pam["images"])
    matched = len(rects)
    total = len(pam["images"])
    if matched < total:
        warnings.append("atlas rects recovered for %d/%d PAM images by alpha window "
                        "matching" % (matched, total))
        missing = [pam["images"][i]["name"] for i in range(total) if i not in rects]
        warnings.append("images without a packed rect: " + ", ".join(missing[:8])
                        + (" ..." if len(missing) > 8 else ""))

    key_name = "shuttle_" + base
    safe, out_dir = resolve(out_root, key_name)
    os.makedirs(out_dir, exist_ok=True)
    texture_name = "texture.png"
    png_path = os.path.join(out_dir, texture_name)
    replaceable = unsupported_colour and ptx.format_id in PLACEHOLDER_FORMATS
    body = blank_page(rgba) if (replaceable and placeholder) else rgba
    write_png(png_path, body, page_w, page_h)
    if ptx.format_id == 160 and not (replaceable and placeholder):
        preview = "texture_alpha.png"
        write_png(os.path.join(out_dir, preview), stretch_preview(rgba), page_w, page_h)
        warnings.append("wrote %s (intensity duplicated into alpha) so the flat format 160 "
                        "field composites into a legible outline" % preview)

    skeleton, atlas = build_dragonbones(pam, rects, page, texture_name, key_name)
    if not skeleton["armature"][0]["animation"]:
        warnings.append("no PopAnim track produced DragonBones slot animation")
    for name, doc in (("skeleton.json", skeleton), ("atlas.json", atlas)):
        with open(os.path.join(out_dir, name), "w", encoding="utf-8") as fh:
            json.dump(doc, fh, ensure_ascii=False, indent=1)

    sizes = {"texture.png": os.path.getsize(png_path),
             "skeleton.json": os.path.getsize(os.path.join(out_dir, "skeleton.json")),
             "atlas.json": os.path.getsize(os.path.join(out_dir, "atlas.json"))}
    meta = {
        "key": key_name,
        "prefab": base,
        "group": "shuttle",
        "armature": key_name,
        "animations": [a["name"] for a in skeleton["armature"][0]["animation"]],
        "size": list(page),
        "texture_size": list(page),
        "armatures": [key_name],
        "atlas": "atlas.json",
        "texture": texture_name,
        "skeleton": {
            "frameRate": skeleton["frameRate"],
            "version": skeleton["version"],
            "name": key_name,
            "bytes": sizes["skeleton.json"],
        },
        "root_scale": 0.05,
        "warnings": warnings,
        "source_mtime": datetime.fromtimestamp(os.path.getmtime(rsb.path),
                                               timezone.utc).isoformat(timespec="seconds"),
        "color_fidelity": ("unsupported: format %d colour layout not recovered "
                           "(noise fraction %.3f); texture.png is fully transparent "
                           "(blank_page) -- see docs/reviews/2026-11-29-pirate-firebreather.md"
                           % (ptx.format_id, noise))
                          if unsupported_colour else
                          ("ASTC LDR %dx%d block decode (texture2ddecoder), full RGBA"
                           % ASTC_BLOCKS[ptx.format_id])
                          if ptx.format_id in ASTC_BLOCKS else
                          ("format 160: greyscale intensity map from byte phase 3 at half "
                           "the declared size; colour channels unresolved (see "
                           "docs/reviews/2026-11-26-art-fmt160.md)")
                          if ptx.format_id == 160 else
                          ("exact base colours per 4x4 sub-block; per-texel ETC1 "
                           "modifier mapping unverified (see docs/reviews/"
                           "2026-11-20-obb-art.md)") if modifiers else
                          "flat sub-block base colours only",
        "extractor": "tools/obb_art.py (1BSR v4 -> PopAnim -> DragonBones 5.5)",
        "source": {
            "obb": os.path.basename(rsb.path),
            "subgroups": {"animation": common.name, "texture": hi.name},
            "ptx": {"index": ptx.index, "width": ptx.width, "height": ptx.height,
                    "row_bytes": ptx.row_bytes, "format_id": ptx.format_id,
                    "record_bytes": ptx_format_info(ptx.format_id)[0]},
            "popanim": {"version": pam["version"], "frame_rate": pam["frame_rate"],
                        "canvas": pam["size"], "images": total,
                        "tracks": len(pam["tracks"]),
                        "consumed_bytes": pam["consumed"],
                        "stream_bytes": pam["stream_len"]},
            "atlas_rects": {"matched": matched, "total": total},
        },
        "pageNoise": round(noise, 4),
        "placeholderTint": None,
    }
    with open(os.path.join(out_dir, "meta.json"), "w", encoding="utf-8") as fh:
        json.dump(meta, fh, ensure_ascii=False, indent=1)

    digests = {}
    for name in ("skeleton.json", "atlas.json", "texture.png", "meta.json"):
        with open(os.path.join(out_dir, name), "rb") as fh:
            digests[name] = hashlib.sha256(fh.read()).hexdigest()

    result = {"out_dir": out_dir, "key": key_name, "seconds": round(time.time() - t0, 2),
              "bytes": sum(sizes.values()) + os.path.getsize(os.path.join(out_dir, "meta.json")),
              "noise": round(noise, 4), "unsupported": unsupported_colour,
              "images": total, "rects": matched, "animations": len(skeleton["armature"][0]["animation"]),
              "page": page, "warnings": warnings, "sha256": digests, "meta": meta}
    if verbose:
        print("[one] %-28s -> %s" % (base, out_dir))
        print("      page=%dx%d images=%d rects=%d animations=%d noise=%.3f%s %.2fs %d bytes"
              % (page[0], page[1], total, matched,
                 len(skeleton["armature"][0]["animation"]), noise,
                 " UNSUPPORTED-COLOUR" if unsupported_colour else "",
                 result["seconds"], result["bytes"]))
        for name, dg in digests.items():
            print("      %-14s sha256=%s" % (name, dg))
        for wmsg in warnings:
            print("      ! %s" % wmsg)
    return result


# ------------------------------------------------------------------------ probe
def cmd_probe(rsb: RSB, needle: str, listing: str | None) -> None:
    v = rsb.header
    groups = rsb.subgroups
    print("== 1BSR bundle ==")
    print("  path            %s (%d bytes)" % (rsb.path, os.path.getsize(rsb.path)))
    print("  version         %d   header %d bytes" % (v[H["VERSION"]], rsb.header_size))
    print("  file_list       off=%d size=%d" % (v[H["FILE_LIST_OFFSET"]], v[H["FILE_LIST_SIZE"]]))
    print("  subgroup_info   off=%d entries=%d entry_size=%d"
          % (v[H["SUBGROUP_INFO_OFFSET"]], v[H["SUBGROUP_INFO_ENTRIES"]],
             v[H["SUBGROUP_INFO_ENTRY_SIZE"]]))
    print("  group_info      entries=%d entry_size=%d" % (v[H["GROUP_INFO_ENTRIES"]],
                                                          v[H["GROUP_INFO_ENTRY_SIZE"]]))
    print("  autopool_info   entries=%d entry_size=%d" % (v[H["AUTOPOOL_ENTRIES"]],
                                                          v[H["AUTOPOOL_ENTRY_SIZE"]]))
    print("  ptx_info        off=%d entries=%d entry_size=%d"
          % (v[H["PTX_OFFSET"]], v[H["PTX_ENTRIES"]], v[H["PTX_ENTRY_SIZE"]]))

    kinds: dict[str, int] = {}
    flag_hist: dict[int, int] = {}
    for sg in groups:
        kinds[sg.stream_kind] = kinds.get(sg.stream_kind, 0) + 1
        flag_hist[sg.flags] = flag_hist.get(sg.flags, 0) + 1
    print("\n== subgroup table (%d entries) ==" % len(groups))
    print("  stream kinds    " + ", ".join("%s=%d" % kv for kv in sorted(kinds.items())))
    print("  compression flags " + ", ".join("0x%x=%d" % kv for kv in sorted(flag_hist.items())))
    print("  NOTE: the per-subgroup file-name table inside the RSG INFO block is not "
          "the pyvz2 layout on this build (see docs/reviews/2026-11-20-obb-art.md); "
          "subgroups are addressed by name and streams are unpacked directly.")

    bases: dict[str, dict] = rsb.extractable_bases()
    cand = sorted(b for b in bases if needle.lower() in b.lower())
    print("\n== catalog: %d bases, %d matching %r ==" % (len(bases), len(cand), needle))
    print("  %-28s %-5s %-5s %-10s %-9s %-9s %s"
          % ("subgroup", "idx", "ptx", "entries", "kind", "flags", "size/data/img"))
    show = cand[:40] if cand else sorted(bases)[:40]
    for base in show:
        for sg in rsb.subgroups_of(base):
            print("  %-28s %-5d %-5d %-10d %-9s 0x%-7x %d/%d/%d"
                  % (sg.name, sg.index, sg.image_id, sg.entries, sg.stream_kind,
                     sg.flags, sg.size, sg.data_dsize, sg.image_dsize))
    if len(show) < len(cand):
        print("  ... %d more bases" % (len(cand) - len(show)))

    target = listing or (cand[0] if cand else None)
    if target:
        common, _ = rsb.parts(target)
        if common is None:
            print("\n[listing] %s has no _COMMON/_Common subgroup" % target)
            return
        data = rsb.stream(common, "data")
        pam = decode_pam(data)
        print("\n== payload listing of %s (idx %d) ==" % (common.name, common.index))
        print("  data stream %d bytes compressed -> %d bytes decompressed (flags=0x%x bit1=data)"
              % (common.data_csize, common.data_dsize, common.flags))
        print("  PopAnim v%d  frame_rate=%d  canvas=%sx%s  images=%d tracks=%d"
              % (pam["version"], pam["frame_rate"], pam["size"][0], pam["size"][1],
                 len(pam["images"]), len(pam["tracks"])))
        print("  %-4s %-8s %-11s %-22s %s" % ("idx", "w", "h", "flags", "name"))
        for i, im in enumerate(pam["images"]):
            tr = im["transform"] or []
            fl = "scale=%.3f/%.3f" % (tr[0], tr[3]) if len(tr) == 6 else "v1"
            print("  %-4d %-8d %-11d %-22s %s"
                  % (i, im["width"], im["height"], 0, im["name"]))
        print("  -- tracks --")
        for tr in pam["tracks"] + ([pam["main"]] if pam["main"] else []):
            labels = [f["label"] for f in tr["frames"] if f["label"]]
            print("  %-30s reserved=%-16s fps=%-5.0f frames=%-4d work_area=%s labels=%s"
                  % (tr["name"], tr["reserved"] or "-", tr["frame_rate"] or 0,
                     len(tr["frames"]), tr["work_area"], labels[:6]))
        for suffix in ("_1536", "_768"):
            sg = rsb.find(target, (suffix,), want_image=True)
            if sg is None:
                continue
            ptx = rsb.ptx[sg.image_id]
            print("  texture %-16s idx=%-5d ptx=%-5d %dx%d row=%d fmt=%d  img %d->%d bytes"
                  % (sg.name, sg.index, ptx.index, ptx.width, ptx.height,
                     ptx.row_bytes, ptx.format_id, sg.image_csize, sg.image_dsize))


# ------------------------------------------------------- pack PopAnim mapping
def _find_obb() -> str:
    """Locate the 1BSR OBB: $PVZ_OBB, then main.*.obb next to or above this file."""
    env = os.environ.get("PVZ_OBB")
    if env:
        return env
    here = os.path.dirname(os.path.abspath(__file__))
    roots = [here]
    for _ in range(4):                     # tools/ -> repo -> project root -> drive
        roots.append(os.path.dirname(roots[-1]))
    for root in roots:
        hits = sorted(glob.glob(os.path.join(root, "main.*.obb")))
        if hits:
            return hits[0]
    return os.path.join(here, "main.460.com.ea.game.pvz2_shu.obb")


def _find_out() -> str:
    """Locate the art library: $PVZ_ASSETS, then PvZ2SHUTTLE/assets/db/shuttle nearby."""
    env = os.environ.get("PVZ_ASSETS")
    if env:
        return env
    here = os.path.dirname(os.path.abspath(__file__))
    roots = [here]
    for _ in range(4):                     # tools/ -> repo -> project root -> drive
        roots.append(os.path.dirname(roots[-1]))
    for root in roots:
        cand = os.path.join(root, "PvZ2SHUTTLE", "assets", "db", "shuttle")
        if os.path.isdir(cand):
            return cand
    return os.path.join("PvZ2SHUTTLE", "assets", "db", "shuttle")


DEFAULT_OBB = _find_obb()
DEFAULT_OUT = _find_out()
def _find_pack_dir() -> str:
    """Locate the pack dump: $PVZ_PACK_JSON, then work/obb_packages near this file."""
    env = os.environ.get("PVZ_PACK_JSON")
    if env:
        return env
    here = os.path.dirname(os.path.abspath(__file__))
    roots = [here]
    for _ in range(4):
        roots.append(os.path.dirname(roots[-1]))
    for root in roots:
        cand = os.path.join(root, "work", "obb_packages")
        if os.path.isdir(cand):
            return cand
    return os.path.join(roots[1], "work", "obb_packages")


DEFAULT_PACK_JSON = _find_pack_dir()


def norm_popanim(name: str) -> str:
    """`POPANIM_PLANT_SUNFLOWER` / `PLANTSUNFLOWER` -> `plantsunflower`."""
    s = name.lower().replace("_", "")
    return s[len("popanim"):] if s.startswith("popanim") else s


def load_popanim_map(pack_dir: str | None) -> dict[str, str]:
    """normalized key -> PopAnim string, harvested from the decoded pack JSONs.

    The OBB subgroups are named after the PopAnim identifier with the underscores
    stripped (`PLANTSUNFLOWER`), while content/pack entries carry the real
    `PopAnim` (`POPANIM_PLANT_SUNFLOWER`).  Nothing inside the OBB ties the two
    together, so the mapping is rebuilt from `work/obb_packages/*.json`.
    """
    import glob
    pack_dir = pack_dir or DEFAULT_PACK_JSON
    out: dict[str, str] = {}
    if not os.path.isdir(pack_dir):
        return out
    seen = set()

    def walk(node):
        if isinstance(node, dict):
            for key, val in node.items():
                if key == "PopAnim" and isinstance(val, str) and val not in seen:
                    seen.add(val)
                    out.setdefault(norm_popanim(val), val)
                walk(val)
        elif isinstance(node, list):
            for val in node:
                walk(val)

    for path in glob.glob(os.path.join(pack_dir, "*.json")):
        if os.path.basename(path).startswith("_"):
            continue
        try:
            with open(path, encoding="utf-8") as fh:
                walk(json.load(fh))
        except (OSError, ValueError):
            continue
    return out


def popanim_candidates(base: str) -> list[str]:
    """Lookup keys for one subgroup base, most specific first.

    Pack names carry a creature-class prefix on top of the type name, e.g.
    ``POPANIM_ZOMBIE_ZOMBIE_AF_BALD`` for subgroup ``ZOMBIEAFBALDGROUP`` -- the
    prefix repeats the leading ``ZOMBIE``, so the prefixed form must be tried
    even when the stem already starts with it.
    """
    key = norm_popanim(base)
    stems = [key]
    if key.endswith("group"):
        stems.append(key[:-len("group")])
    out: list[str] = []
    for stem in stems:
        out.append(stem)
        for prefix in ("plant", "zombie"):
            if not stem.startswith(prefix):
                out.append(prefix + stem)
    # doubled creature prefix (POPANIM_ZOMBIE_ZOMBIE_*); tried last so the
    # shorter, more specific keys keep winning when both resolve
    for stem in stems:
        for prefix in ("plant", "zombie"):
            if stem.startswith(prefix):
                out.append(prefix + stem)
    return out


def resolve_popanim(base: str, popmap: dict[str, str]) -> str | None:
    for key in popanim_candidates(base):
        if key in popmap:
            return popmap[key]
    return None


def extract_pages(rsb: RSB, base: str, out_root: str, verbose: bool = True,
                  modifiers: bool = True) -> dict:
    """Decode the texture pages of a base that ships pictures but no animation.

    The four-file DragonBones set needs a PopAnim package, which some bases genuinely do
    not have (``EffectElementReactionGroup`` carries a level-module blob, ``UI_ALWAYSLOADED``
    a UI atlas).  The pages themselves still decode, so they are written as
    ``texture.png`` (largest page) plus ``texture_<subgroup>.png`` and a ``meta.json`` that
    records the format, the stream length, the inferred page size and every decoder
    warning -- that is what makes the unresolved-colour case auditable.
    """
    t0 = time.time()
    pages = [sg for sg in rsb.subgroups_of(base) if sg.has_image]
    if not pages:
        raise LookupError("no texture subgroup for %s" % base)
    pages.sort(key=lambda sg: (-sg.size, sg.name))
    safe, out_dir = resolve(out_root, base)
    os.makedirs(out_dir, exist_ok=True)

    written = []
    warnings: list[str] = []
    first_ptx = None
    for n, sg in enumerate(pages):
        payload = rsb.stream(sg, "image")
        if payload is None:
            warnings.append("%s has no image stream" % sg.name)
            continue
        ptx = rsb.ptx[sg.image_id]
        rgba, w1 = ptx_decode(payload, ptx, modifiers=modifiers)
        dw, dh = ptx_pixels_dims(ptx, payload)
        name = "texture.png" if n == 0 else "texture_%s.png" % sg.name
        path = os.path.join(out_dir, name)
        write_png(path, rgba, dw, dh)
        if ptx.format_id == 160:
            write_png(os.path.join(out_dir, "texture_alpha.png" if n == 0
                                   else "texture_%s_alpha.png" % sg.name),
                      stretch_preview(rgba), dw, dh)
        written.append({"file": name, "subgroup": sg.name, "format": ptx.format_id,
                        "declared": [ptx.width, ptx.height], "stream_bytes": len(payload),
                        "size": [dw, dh], "bytes": os.path.getsize(path)})
        warnings += ["%s: %s" % (sg.name, w) for w in w1]
        first_ptx = first_ptx or ptx
        if verbose:
            print("[pages] %-32s %-28s fmt=%-3d %dx%d -> %dx%d %d B"
                  % (base, sg.name, ptx.format_id, ptx.width, ptx.height, dw, dh,
                     os.path.getsize(path)))

    meta = {
        "key": base,
        "prefab": base,
        "group": "shuttle-art",
        "kind": "texture-pages-only",
        "pages": written,
        "texture": written[0]["file"] if written else None,
        "texture_size": written[0]["size"] if written else None,
        "format": first_ptx.format_id if first_ptx else None,
        "warnings": warnings,
        "color_fidelity": ("format 160: greyscale intensity map from byte phase 3, colour "
                           "channels unresolved" if first_ptx and first_ptx.format_id == 160
                           else ptx_format_info(first_ptx.format_id)[1] if first_ptx else ""),
        "extractor": "tools/obb_art.py",
    }
    with open(os.path.join(out_dir, "meta.json"), "w", encoding="utf-8") as fh:
        json.dump(meta, fh, ensure_ascii=False, indent=1)
    return {"base": base, "dir": safe, "seconds": round(time.time() - t0, 2),
            "pages": written, "warnings": warnings}


def cmd_only(rsb: RSB, out_root: str, bases: list[str], pack_dir: str | None = None,
             modifiers: bool = True, placeholder: bool = False) -> int:
    """``--only BASE[,BASE...]``: extract exactly these bases and say what happened.

    A base that has a PopAnim package goes through the normal four-file path.  When the
    four-file set is impossible (no PopAnim) the texture pages are still decoded, so a
    caller asking about one flaky base gets its picture instead of only a stack trace.
    """
    failures = 0
    for raw in bases:
        base = strip_base_suffix(raw.strip())
        if not base:
            continue
        try:
            info = extract_one(rsb, base, out_root, modifiers=modifiers,
                               placeholder=placeholder)
            print("[only] %-32s four-file set  %.2fs  %d B"
                  % (base, info.get("seconds", 0.0), int(info.get("bytes") or 0)))
        except Exception as exc:                      # noqa: BLE001 - reported below
            print("[only] %-32s four-file set unavailable: %s: %s"
                  % (base, type(exc).__name__, exc))
            try:
                info = extract_pages(rsb, base, out_root, modifiers=modifiers)
                print("[only] %-32s pages only      %.2fs  %d page(s)"
                      % (base, info["seconds"], len(info["pages"])))
            except Exception as exc2:                 # noqa: BLE001 - counted as failure
                print("[only] %-32s FAILED %s: %s" % (base, type(exc2).__name__, exc2))
                failures += 1
    return failures


def rebuild_index(out_root: str, pack_dir: str | None) -> dict:
    """Re-resolve ``popAnim`` for every catalogued base and rewrite index.json.

    A base that was extracted before the mapping rule improved keeps the old
    ``popAnim`` in the index, so this pass repairs the catalogue without
    touching a single extracted file.
    """
    idx_path = os.path.join(out_root, "index.json")
    with open(idx_path, encoding="utf-8") as fh:
        payload = json.load(fh)
    popmap = load_popanim_map(pack_dir)
    items = payload.get("items") or []
    # A base decoded by ``--one``/``--only`` after the last full pass has a directory on
    # disk but no index entry.  Adopt those here (same fields as ``cmd_all``'s ``adopt``),
    # so a repaired decoder can be shipped without re-extracting the whole catalogue.
    known = {i["base"] for i in items}
    added = []
    for entry in sorted(glob.glob(os.path.join(out_root, "shuttle_*"))):
        if not os.path.isdir(entry):
            continue
        name = os.path.basename(entry)
        base = name[len("shuttle_"):]
        if base in known:
            continue
        files = {n: os.path.join(entry, n) for n in
                 ("skeleton.json", "atlas.json", "texture.png", "meta.json")}
        if not all(os.path.isfile(p) for p in files.values()):
            continue
        try:
            with open(files["meta.json"], encoding="utf-8") as fh:
                meta = json.load(fh)
        except (OSError, ValueError):
            continue
        digests = {}
        for key, path in sorted(files.items()):
            with open(path, "rb") as fh:
                digests[key.split(".")[0]] = hashlib.sha256(fh.read()).hexdigest()
        src = meta.get("source") or {}
        pop = src.get("popanim") or {}
        items.append({
            "base": base,
            "popAnim": None,
            "dir": entry,
            "images": int(pop.get("images") or 0),
            "animations": len(meta.get("animations") or []),
            "rects": int((src.get("atlas_rects") or {}).get("matched") or 0),
            "rects_missing": 0,
            "page": list(meta.get("texture_size") or meta.get("size") or []),
            "bytes": sum(os.path.getsize(p) for p in files.values()),
            "seconds": None,
            "sha256": digests,
        })
        added.append(base)
        print("[reindex] adopted %s (directory on disk, not in the index)" % base)
    known |= set(added)
    # Repair entries whose ``dir`` is a bare directory name: ``--art-audit`` joins the
    # four file names onto it, so a bare name only resolves when the process happens to
    # run inside the output directory.
    for it in items:
        d = it.get("dir") or ""
        if d and os.path.isdir(d):
            continue
        alt = os.path.join(out_root, os.path.basename(d)) if d else ""
        if alt and os.path.isdir(alt):
            it["dir"] = alt
    before = sum(1 for i in items if i.get("popAnim"))
    for it in items:
        it["popAnim"] = resolve_popanim(it["base"], popmap)
        it["rects_missing"] = max(0, int(it.get("images") or 0) - int(it.get("rects") or 0))
        # Re-hash the four artefacts on disk: a pass such as --unsupported-placeholder
        # rewrites texture.png/meta.json in place, and --art-audit compares against
        # these digests, so a stale entry would report a false mismatch for every
        # rewritten base.
        entry_dir = it.get("dir") or ""
        files = {n: os.path.join(entry_dir, n) for n in
                 ("skeleton.json", "atlas.json", "texture.png", "meta.json")}
        if entry_dir and all(os.path.isfile(path) for path in files.values()):
            digests = {}
            for name, path in files.items():
                with open(path, "rb") as fh:
                    digests[name.split(".")[0]] = hashlib.sha256(fh.read()).hexdigest()
            it["sha256"] = digests
            it["bytes"] = sum(os.path.getsize(path) for path in files.values())
    items.sort(key=lambda i: i["base"])
    matched = sum(1 for i in items if i.get("popAnim"))
    # Re-file bases that carry no art from failures into skipped, so the two
    # counters keep the meaning they were given.
    failures = []
    skips = list(payload.get("skipped") or [])
    skip_bases = {s.get("base") for s in skips}
    added_set = set(added)
    for f in payload.get("failures") or []:
        if f.get("base") in added_set:
            # The decoder now handles it; the index entry above supersedes the failure.
            continue
        if str(f.get("reason", "")).startswith("ValueError: not a PopAnim package"):
            if f.get("base") not in skip_bases:
                skips.append({"base": f.get("base"), "reason": str(f.get("reason"))})
            continue
        failures.append(f)
    skips.sort(key=lambda i: i.get("base") or "")
    counts = payload.setdefault("counts", {})
    counts["ok"] = len(items)
    counts["failed"] = len(failures)
    counts["skipped"] = len(skips)
    counts["bases_total"] = len(items) + len(failures) + len(skips)
    counts["pending"] = 0
    counts["popanim_matched"] = matched
    counts["popanim_null"] = len(items) - matched
    payload["items"] = items
    payload["failures"] = failures
    payload["skipped"] = skips
    payload.setdefault("policy", {})["popanim_source"] = pack_dir
    tmp = idx_path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump(payload, fh, ensure_ascii=False, indent=1)
    for _ in range(40):
        try:
            os.replace(tmp, idx_path)
            break
        except PermissionError:
            time.sleep(0.25)
        except OSError:
            break
    return {"items": len(items), "before": before, "after": matched,
            "failed": len(failures), "skipped": len(skips),
            "popanim_entries": len(popmap), "path": idx_path}


def skip_reason(exc: BaseException) -> str | None:
    """Return a reason string when a base carries no art at all, else ``None``.

    ``CREDITS`` ships a JSON blob where every other base ships a PopAnim package
    (``magic=0x504f547b`` spells ``{TOP`` -- a JSON ``{"TopLevel...`` header), so
    the PopAnim magic check rejects it.  That is not a decoder defect: the base
    genuinely has no texture to cut, and letting it sit in ``failures`` makes the
    ``failed`` counter stop meaning "we broke something".  Anything the decoders
    choke on stays a failure.
    """
    if isinstance(exc, ValueError) and str(exc).startswith("not a PopAnim package"):
        return str(exc)
    return None


def _record_failure(state: dict, base: str, exc: BaseException) -> None:
    """File ``exc`` under ``skipped`` when the base has no art, else under ``failures``."""
    reason = skip_reason(exc)
    if reason is not None:
        state["skipped"][base] = {"base": base, "reason": reason}
        state["failures"].pop(base, None)
        print("[all] %-32s SKIPPED %s" % (base, reason))
        return
    state["failures"][base] = {"base": base,
                               "reason": "%s: %s" % (type(exc).__name__, exc)}
    state["skipped"].pop(base, None)
    print("[all] %-32s FAILED %s: %s" % (base, type(exc).__name__, exc))


def base_rank(base: str) -> int:
    """Batch order: plants, then zombies, then everything else."""
    upper = base.upper()
    if upper.startswith("PLANT"):
        return 0
    if upper.startswith("ZOMBIE"):
        return 1
    return 2


def cmd_all(rsb: RSB, out_root: str, limit: int, needle: str, flat: bool = False,
            placeholder: bool = False,
            pack_dir: str | None = None, resume: bool = True,
            force: bool = False) -> None:
    """Extract every extractable base, keeping <out>/index.json live as we go.

    Batch policy (set by the captain): PLANT* and ZOMBIE* first -- those decide how
    much of the game is visible -- then everything else; inside a group, smallest
    base first so an out-of-space abort happens late.  The index is rewritten after
    every base, so a kill -9 still leaves a usable catalog and --all resumes.
    """
    bases = rsb.extractable_bases()
    todo: list[tuple[int, int, str, int]] = []
    for base, info in bases.items():
        if needle and needle.lower() not in base.lower():
            continue
        common, texture = info["common"], info["texture"]
        weight = sum(sg.size for sg in rsb.subgroups_of(base))
        todo.append((base_rank(base), weight, base, texture.image_id))
    todo.sort()
    total = len(todo)
    if limit:
        todo = todo[:limit]
    pack_dir = pack_dir or DEFAULT_PACK_JSON
    popmap = load_popanim_map(pack_dir)
    rank_name = {0: "PLANT*", 1: "ZOMBIE*", 2: "other"}
    print("[all] %d extractable bases (%d selected)%s"
          % (total, len(todo), "" if not needle else " needle=%r" % needle))
    print("[all] popAnim map: %d pack entries from %s"
          % (len(popmap), pack_dir or "no pack dir"))

    os.makedirs(out_root, exist_ok=True)
    idx_path = os.path.join(out_root, "index.json")
    state = {"items": {}, "failures": {}, "skipped": {}, "aborted_at": None}
    if resume and os.path.exists(idx_path):
        try:
            with open(idx_path, encoding="utf-8") as fh:
                old = json.load(fh)
            for it in old.get("items", []):
                if it.get("base") and all(os.path.exists(os.path.join(it.get("dir", ""), n))
                                          for n in ("skeleton.json", "atlas.json",
                                                    "texture.png", "meta.json")):
                    state["items"][it["base"]] = it
            for f in old.get("failures", []):
                if f.get("base"):
                    state["failures"][f["base"]] = f
            for f in old.get("skipped", []):
                if f.get("base"):
                    state["skipped"][f["base"]] = f
            print("[all] resume: %d base(s) on disk, %d skipped, %d failed"
                  % (len(state["items"]), len(state["skipped"]), len(state["failures"])))
        except (OSError, ValueError) as exc:
            print("[all] resume ignored (%s: %s)" % (type(exc).__name__, exc))

    def flush(progress_extra: dict | None = None) -> None:
        items = sorted(state["items"].values(), key=lambda i: i["base"])
        fails = sorted(state["failures"].values(), key=lambda i: i["base"])
        skips = sorted(state["skipped"].values(), key=lambda i: i["base"])
        matched = sum(1 for i in items if i.get("popAnim"))
        payload = {
            "generated_at": datetime.now(timezone.utc).isoformat(timespec="seconds"),
            "obb": os.path.abspath(rsb.path),
            "out": os.path.abspath(out_root),
            "source": "SHUTTLE OBB (1BSR v4) via tools/obb_art.py",
            "format": "PopAnim -> DragonBones 5.5 conversion",
            "policy": {
                "order": "PLANT* then ZOMBIE* then other; size ascending inside a group",
                "color": "flat 4x4 base colours" if flat else "etc1 base + modifiers",
                "popanim_source": pack_dir,
            },
            "counts": {"bases_total": total, "ok": len(items), "failed": len(fails),
                       "skipped": len(skips),
                       "pending": total - len(items) - len(fails) - len(skips),
                       "popanim_matched": matched,
                       "popanim_null": len(items) - matched},
            "progress": dict({"done": len(items) + len(fails) + len(skips), "total": total,
                              "aborted_at": state["aborted_at"]},
                             **(progress_extra or {})),
            "items": items,
            "failures": fails,
            "skipped": skips,
        }
        tmp = idx_path + ".tmp"
        with open(tmp, "w", encoding="utf-8") as fh:
            json.dump(payload, fh, ensure_ascii=False, indent=1)
        for attempt in range(40):          # a reader may hold index.json for a moment
            try:
                os.replace(tmp, idx_path)
                return
            except PermissionError:
                time.sleep(0.25)
            except OSError:
                break
        try:                               # last resort: never lose the catalog
            with open(idx_path, "w", encoding="utf-8") as fh:
                json.dump(payload, fh, ensure_ascii=False, indent=1)
            os.remove(tmp)
        except OSError:
            pass

    def adopt(base: str) -> dict | None:
        """Re-use a directory left by an earlier run (same deterministic bytes)."""
        out_dir = os.path.join(out_root, "shuttle_" + base)
        names = ("skeleton.json", "atlas.json", "texture.png", "meta.json")
        if not all(os.path.exists(os.path.join(out_dir, n)) for n in names):
            return None
        digests = {}
        for name in names:
            with open(os.path.join(out_dir, name), "rb") as fh:
                digests[name] = hashlib.sha256(fh.read()).hexdigest()
        try:
            with open(os.path.join(out_dir, "meta.json"), encoding="utf-8") as fh:
                meta = json.load(fh)
        except (OSError, ValueError):
            return None
        images = (meta.get("source", {}).get("popanim", {}) or {}).get("images") or 0
        rects = (meta.get("source", {}).get("atlas_rects", {}) or {}).get("matched") or 0
        return {
            "base": base,
            "popAnim": resolve_popanim(base, popmap),
            "dir": out_dir,
            "images": images,
            "animations": len(meta.get("animations") or []),
            "rects": rects,
            "rects_missing": max(0, images - rects),
            "page": meta.get("texture_size") or [0, 0],
            "bytes": sum(os.path.getsize(os.path.join(out_dir, n)) for n in names),
            "seconds": 0.0,
            "sha256": {"skeleton": digests["skeleton.json"],
                       "atlas": digests["atlas.json"],
                       "texture": digests["texture.png"],
                       "meta": digests["meta.json"]},
        }

    done = 0
    for rank, size, base, imgid in todo:
        done += 1
        if base in state["items"] and not force:
            continue
        if not force:
            adopted = adopt(base)
            if adopted is not None:
                state["items"][base] = adopted
                state["failures"].pop(base, None)
                state["skipped"].pop(base, None)
                flush({"rank": rank_name.get(rank, "?"), "last_base": base})
                continue
        try:
            res = extract_one(rsb, base, out_root, modifiers=not flat,
                              placeholder=placeholder)
            sha = res["sha256"]
            state["items"][base] = {
                "base": base,
                "popAnim": resolve_popanim(base, popmap),
                "dir": res["out_dir"],
                "images": res["images"],
                "animations": res["animations"],
                "rects": res["rects"],
                "rects_missing": res["images"] - res["rects"],
                "page": list(res["page"]),
                "bytes": res["bytes"],
                "seconds": res["seconds"],
                "sha256": {"skeleton": sha["skeleton.json"], "atlas": sha["atlas.json"],
                           "texture": sha["texture.png"], "meta": sha["meta.json"]},
            }
            state["failures"].pop(base, None)
            state["skipped"].pop(base, None)
        except OSError as exc:
            if getattr(exc, "errno", None) == 28:      # ENOSPC: stop, keep the catalog
                state["aborted_at"] = {"base": base, "reason": "ENOSPC: %s" % exc,
                                       "done": done - 1, "of": len(todo)}
                state["failures"][base] = {"base": base, "reason": "aborted (ENOSPC)"}
                flush()
                print("[all] ABORTED at %s (disk full) -- %d/%d done, index kept at %s"
                      % (base, done - 1, len(todo), idx_path))
                return
            _record_failure(state, base, exc)
        except Exception as exc:                   # record verbatim, keep walking
            _record_failure(state, base, exc)
        flush({"rank": rank_name.get(rank, "?"), "last_base": base})
        if done % 10 == 0 or base in state["failures"] or base in state["skipped"]:
            print("[all] %4d/%d  ok=%d failed=%d skipped=%d  %-32s %.1fs"
                  % (done, len(todo), len(state["items"]), len(state["failures"]),
                     len(state["skipped"]), base,
                     state["items"].get(base, {}).get("seconds", 0.0)))
    flush()
    print("[all] ok=%d failed=%d skipped=%d aborted=%s -> %s"
          % (len(state["items"]), len(state["failures"]), len(state["skipped"]),
             bool(state["aborted_at"]), idx_path))


def cmd_audit(rsb: RSB, out_root: str, needle: str) -> int:
    """`--art-audit`: print one row per catalogued base and re-hash its four files.

    Answers "is base X in the library, with which texture page, and are the files on
    disk still what the index says" without loading a single stream -- everything
    comes from `<out>/index.json` plus the four artefacts.  Returns the number of
    digests that did not match (0 == clean).
    """
    idx_path = os.path.join(out_root, "index.json")
    if not os.path.exists(idx_path):
        print("error: no index at %s (run --all first)" % idx_path, file=sys.stderr)
        return -1
    with open(idx_path, encoding="utf-8") as fh:
        idx = json.load(fh)
    items = sorted(idx.get("items", []), key=lambda i: i["base"])
    if needle:
        items = [i for i in items if needle.lower() in i["base"].lower()]
    counts = idx.get("counts", {})
    print("== art audit: %s ==" % idx_path)
    print("   counts: %s" % ", ".join("%s=%s" % kv for kv in sorted(counts.items())))
    print("   %-34s %-6s %-11s %-7s %-7s %-9s %s"
          % ("base", "fmt", "page", "images", "anims", "files/B", "popAnim"))
    mismatches = 0
    total_bytes = 0
    noisy_by_fmt: dict[object, int] = {}
    noisy_total = 0
    replaced_total = 0
    replaced_by_fmt: dict[object, int] = {}
    try:
        from PIL import Image as _Image
    except ImportError:                       # pragma: no cover - Pillow is optional
        _Image = None
    for item in items:
        out_dir = item.get("dir", "")
        meta = {}
        try:
            with open(os.path.join(out_dir, "meta.json"), encoding="utf-8") as fh:
                meta = json.load(fh)
        except (OSError, ValueError):
            pass
        ptx = meta.get("source", {}).get("ptx", {})
        fmt = ptx.get("format_id", "?")
        page = item.get("page") or [ptx.get("width", "?"), ptx.get("height", "?")]
        files = 0
        size = 0
        texture_blob = None
        for short, fname in (("skeleton", "skeleton.json"), ("atlas", "atlas.json"),
                             ("texture", "texture.png"), ("meta", "meta.json")):
            path = os.path.join(out_dir, fname)
            try:
                with open(path, "rb") as fh:
                    blob = fh.read()
            except OSError:
                print("   ! missing %s" % path)
                mismatches += 1
                continue
            files += 1
            size += len(blob)
            if short == "texture":
                texture_blob = blob
            want = item.get("sha256", {}).get(short)
            got = hashlib.sha256(blob).hexdigest()
            if want and want != got:
                print("   ! %s/%s sha256 %s != index %s" % (item["base"], fname, got, want))
                mismatches += 1
        total_bytes += size
        if (meta.get("color_fidelity") or "").startswith("unsupported"):
            replaced_total += 1
            replaced_by_fmt[fmt] = replaced_by_fmt.get(fmt, 0) + 1
        recorded = meta.get("pageNoise")
        if isinstance(recorded, (int, float)):
            noise = float(recorded)
            if noise > NOISY_PAGE_THRESHOLD:
                noisy_total += 1
                noisy_by_fmt[fmt] = noisy_by_fmt.get(fmt, 0) + 1
        elif texture_blob is not None and _Image is not None:
            try:
                with _Image.open(io.BytesIO(texture_blob)) as im:
                    page_rgba = im.convert("RGBA")
                    noise = page_noise_fraction(page_rgba.tobytes(),
                                                page_rgba.width, page_rgba.height)
            except Exception:                  # noqa: BLE001 - a broken page must not stop the audit
                noise = 0.0
            if noise > NOISY_PAGE_THRESHOLD:
                noisy_total += 1
                noisy_by_fmt[fmt] = noisy_by_fmt.get(fmt, 0) + 1
        print("   %-34s %-6s %-11s %-7s %-7s %-9s %s"
              % (item["base"], fmt, "%sx%s" % (page[0], page[1]),
                 item.get("images", "?"), item.get("animations", "?"),
                 "%d/%d" % (files, size), item.get("popAnim") or "-"))
    if _Image is None:
        print("   noisy pages: unavailable (Pillow not installed)")
    else:
        detail = " / ".join("fmt%s %d" % (k, v) for k, v in sorted(noisy_by_fmt.items()))
        print("   noisy pages: %d base(s)%s" % (
            noisy_total, (" (%s)" % detail) if detail else ""))
        kept = noisy_total - replaced_total
        print("   blanked (transparent): %d base(s)%s (kept noisy: %d)"
              % (replaced_total,
                 (" (%s)" % " / ".join("fmt%s %d" % (k, v)
                                       for k, v in sorted(replaced_by_fmt.items())))
                 if replaced_by_fmt else "", kept))
    print("== %d base(s), %d file(s), %d B, %d digest mismatch(es) =="
          % (len(items), 4 * len(items), total_bytes, mismatches))
    return mismatches


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Extract SHUTTLE art from a 1BSR v4 OBB")
    ap.add_argument("--obb", default=DEFAULT_OBB)
    ap.add_argument("--out", default=DEFAULT_OUT)
    ap.add_argument("--probe", action="store_true")
    ap.add_argument("--one", metavar="BASE")
    ap.add_argument("--unsupported-placeholder", dest="unsupported_placeholder",
                    action="store_true", default=True,
                    help="replace a page whose colour layout is not recovered with an "
                         "alpha-only placeholder tinted with the page average colour "
                         "(default; formats 150/160)")
    ap.add_argument("--ship-decodes", dest="unsupported_placeholder",
                    action="store_false",
                    help="opt out: ship the raw decode of a noisy page instead of the "
                         "placeholder (kept for A/B work on the format)")
    ap.add_argument("--only", metavar="BASE[,BASE...]",
                    help="extract exactly these bases (comma separated); falls back to "
                         "texture pages when a base has no PopAnim package")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--repeat", type=int, default=1)
    ap.add_argument("--needle", default="SUNFLOWER")
    ap.add_argument("--list", metavar="BASE", help="with --probe: which base to list")
    ap.add_argument("--flat", action="store_true",
                    help="drop the ETC1 per-texel modifiers (sub-block base colours only)")
    ap.add_argument("--pack-json", dest="pack_json", default=None,
                    help="decoded pack JSON dir used to resolve each base's PopAnim "
                         "(default: work/obb_packages)")
    ap.add_argument("--no-resume", action="store_true",
                    help="with --all: ignore an existing index.json instead of skipping "
                         "bases that are already on disk")
    ap.add_argument("--force", action="store_true",
                    help="with --all: re-extract bases that are already in the index")
    ap.add_argument("--reindex", action="store_true",
                    help="re-resolve popAnim for every catalogued base and rewrite "
                         "index.json (no extraction)")
    ap.add_argument("--art-audit", dest="art_audit", action="store_true",
                    help="print one row per catalogued base (fmt/page/images/animations/"
                         "file count) and re-hash its four files; --needle filters")
    args = ap.parse_args(argv)

    if not os.path.exists(args.obb):
        print("error: OBB not found: %s" % args.obb, file=sys.stderr)
        return 2
    rsb = RSB(args.obb)
    try:
        if args.probe:
            cmd_probe(rsb, args.needle, args.list)
        if args.one:
            base = strip_base_suffix(args.one)
            for run in range(max(1, args.repeat)):
                if run:
                    print("[one] repeat %d" % run)
                extract_one(rsb, base, args.out, modifiers=not args.flat,
                            placeholder=args.unsupported_placeholder)
        if args.only:
            bad = cmd_only(rsb, args.out, args.only.split(","),
                           pack_dir=args.pack_json, modifiers=not args.flat,
                           placeholder=args.unsupported_placeholder)
            if bad:
                return 1
        if args.all:
            cmd_all(rsb, args.out, args.limit, args.needle, args.flat,
                    placeholder=args.unsupported_placeholder,
                    pack_dir=args.pack_json, resume=not args.no_resume, force=args.force)
        if args.reindex:
            res = rebuild_index(args.out, args.pack_json)
            print("[reindex] %s: %d item(s), popAnim %d -> %d (map: %d entries)"
                  % (res["path"], res["items"], res["before"], res["after"],
                     res["popanim_entries"]))
        if args.art_audit:
            bad = cmd_audit(rsb, args.out, args.needle)
            if bad > 0:
                return 1
        if not (args.probe or args.one or args.only or args.all or args.reindex
                or args.art_audit):
            ap.print_help()
    finally:
        rsb._f.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())





