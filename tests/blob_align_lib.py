"""Shared bits of the blob-table alignment checkers (blob_align_bsp / _campaign / _models / _audio; tests/test_blob_alignment.py). Junior, #491.
A checker function takes a Ctx (one baked file) and returns Table rows: where a table the loader reads through a typed pointer / struct / 32 bit load starts in the FILE, the
alignment its element needs on the SH-4 (2 for u16, 4 for u32 / float / structs holding them, 8 for u64 / double, 32 for store queue / DMA sources) and, for an array of fixed size
rows, the row size in the file (stride). A row is a finding when its file offset is not a multiple of the alignment, or its stride is not. Tables the loader reads only by byte or
memcpy are align 1: listed (and counted in the report), never a finding.
A table that really sits off its alignment in the file but is COPIED to an aligned block by the loader (ai.c conversations / participants / gates) is reported at its file offset with
`pins`: (source file, text) pairs that prove the copy is still there. The row passes only while every pin matches the source; remove the copy and the row fails.
What this cannot see: pointers computed at run time, structs the game builds itself, casts of stack bytes, and the allocator's base alignment (assumed 4 or more)."""
import re
import struct
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets_build"


def pin_ok(pins):
    for src, text in pins:
        try:
            if text not in (ROOT / src).read_text(encoding="utf-8", errors="replace"):
                return False
        except OSError:
            return False
    return True


@dataclass
class Table:
    name: str
    offset: int
    align: int
    loader: str = ""
    count: int = 0
    note: str = ""
    base: int = 0
    stride: int = 0           # row size in the file for an array of fixed size rows, 0 = not an array / not known
    pins: tuple = ()          # ((src file, text), ...): the loader copies this table to an aligned block; the row passes only while the pins match

    @property
    def off_bad(self):
        return self.align > 1 and (self.base + self.offset) % self.align != 0

    @property
    def stride_bad(self):
        return self.align > 1 and self.stride > 0 and self.stride % self.align != 0

    @property
    def pinned(self):
        return bool(self.off_bad and self.pins and pin_ok(self.pins))

    @property
    def bad(self):
        return (self.off_bad and not self.pinned) or self.stride_bad


class Ctx:
    def __init__(self, path, root, head_limit=None):
        self.path = Path(path)
        self.rel = self.path.relative_to(root).as_posix()   # "<map>/campaign/ai.bin": relative to disc or disc_mp
        self.map = self.rel.split("/")[0]
        self.size = self.path.stat().st_size
        with open(self.path, "rb") as fh:
            self.data = fh.read(self.size if head_limit is None else min(self.size, head_limit))

    def u32(self, off):
        return struct.unpack_from("<I", self.data, off)[0]

    def u16(self, off):
        return struct.unpack_from("<H", self.data, off)[0]

    def f32(self, off):
        return struct.unpack_from("<f", self.data, off)[0]

    def magic(self, n=4):
        return self.data[:n]


def corpus(roots):
    for root in roots:
        for p in sorted(Path(root).rglob("*")):
            if p.is_file():
                yield p


class Result:
    def __init__(self):
        self.findings = []   # (root/rel, Table): a table off its alignment (or a stride off it)
        self.checked = []    # (root/rel, check name, rows, align1 rows, typed rows, typed rows with a stride)
        self.errors = []     # (root/rel, check name, repr): a checker that could not parse a file
        self.pinned = []     # (root/rel, Table): off alignment in the file, passes only because the source copies it
        self.unmatched = []  # root/rel: matched by no checker of the modules run
        self.zero_rows = []  # (root/rel, size): matched, no rows

    def family_stats(self):
        rows = sum(c[2] for c in self.checked)
        a1 = sum(c[3] for c in self.checked)
        typed = sum(c[4] for c in self.checked)
        strided = sum(c[5] for c in self.checked)
        return dict(files=len(self.checked), rows=rows, align1=a1, typed=typed, typed_with_stride=strided)


def run(modules, roots=None):
    roots = roots or [ASSETS / "disc", ASSETS / "disc_mp"]
    res = Result()
    for root in roots:
        for p in corpus([root]):
            rel = p.relative_to(root).as_posix()
            full = root.name + "/" + rel
            hit = False
            for mod in modules:
                for rx, fn in mod.CHECKS:
                    if not re.search(rx, rel):
                        continue
                    hit = True
                    try:
                        ctx = Ctx(p, root, getattr(mod, "HEAD_LIMIT", None))
                        rows = fn(ctx) or []
                    except Exception as e:   # a checker that cannot parse a file is a result, not a crash
                        res.errors.append((full, fn.__name__, repr(e)))
                        continue
                    typed = [t for t in rows if t.align > 1]
                    res.checked.append((full, fn.__name__, len(rows), len(rows) - len(typed), len(typed), sum(1 for t in typed if t.stride)))
                    if not rows:
                        res.zero_rows.append((full, ctx.size))
                    for t in rows:
                        if t.bad:
                            res.findings.append((full, t))
                        elif t.pinned:
                            res.pinned.append((full, t))
            if not hit:
                res.unmatched.append(full)
    return res
