"""#466 (her b20 boot; her rule 2026-11-22: we NEVER bake ARGB4444 on an opaque picture): a10's cleaned bases (F-TORCH-BUMP-B40: the live normal map is the relief) fell out of RELIEF_FROM_BUMP, the only way an a10 base
is opaque at runtime (convert_bitmaps.opaque_at_runtime), and baked ARGB4444 (4 bit a channel: pink / green speckle, pale blotches) instead of RGB565. Pins:
  Converter   a cleaned base stays opaque at runtime (CLEAN_BASES) and the loop that cleans it records it; mutation proof for both
  Shipped     no map's bitmaps.pak holds an ARGB4444 picture that is opaque (its decoded alpha is all 0xF) or that the opaque_runtime table names; mutation proof on a synthetic pak
  Fit row     level.c names each picture the VRAM fit gives up, at most eight a load, once, not per frame (FIT_ROWS_MAX); mutation proof
The shipped check reads assets_build: a map that is not baked here is skipped, one that is stale fails with the map to rebake."""
import inspect
import json
import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONV = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8", errors="replace")
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
FMT_4444 = 2
F_VQ = 2


def opaque_at_runtime_source(text):
    a = text.index("def opaque_at_runtime(")
    return text[a:text.index("\n\n\ndef ", a)]


def runtime_opaque(text, map_id, tag, relief=(), clean=(), table=()):
    """What convert_bitmaps.opaque_at_runtime (the source in `text`) answers for a plain default base map `tag` of `map_id`."""
    ns = {"MAP_ID": map_id, "RELIEF_FROM_BUMP": {t: object() for t in relief}, "CLEAN_BASES": set(clean), "OPAQUE_AT_RUNTIME": frozenset(table), "OPAQUE_EXCLUDE": frozenset(),
          "CC_COPIES": {}, "ALPHA_FROM_BUMP": {}, "TINT": {}, "REFLECT": {}, "WEAR": {}, "SKY_DOMES": frozenset()}
    exec(opaque_at_runtime_source(text), ns)
    return bool(ns["opaque_at_runtime"](tag, "default", 0, None, None))


def opaque_4444(pak, table=frozenset()):
    """The tags of the ARGB4444 pictures in a bitmaps.pak that are opaque (every texel's alpha nibble is 0xF) or that `table` (the opaque_runtime tags) names. VQ: the codebook entries the indices use."""
    count, = struct.unpack_from("<I", pak, 4)
    bad = []
    for i in range(count):
        idx, off, size, _ow, _oh, _side, fmt, flags, _mips, bi, _h = struct.unpack_from("<IIIHHHBBBBH8x", pak, 8 + i * 32)
        if fmt != FMT_4444 or size == 0:
            continue
        blob = pak[off:off + size]
        if flags & F_VQ:
            book = struct.unpack_from("<1024H", blob, 0)
            nibbles = [book[u * 4 + k] >> 12 for u in set(blob[2048:]) for k in range(4)]
        else:
            nibbles = [p >> 12 for p in struct.unpack_from("<%dH" % (len(blob) // 2), blob, 0)]
        if (nibbles and all(n == 0xF for n in nibbles)) or (bi == 0 and idx in table):
            bad.append(idx)
    return bad


def synthetic_pak(books):
    """A bitmaps.pak of VQ ARGB4444 entries: tag 10 + k, the codebook `books[k]` (alpha nibble of every texel), every index 0."""
    blobs, rows, hdr = b"", b"", (8 + 32 * len(books) + 31) & ~31
    for k, nib in enumerate(books):
        blob = struct.pack("<1024H", *([(nib << 12) | 0x0123] * 1024)) + bytes(64)
        rows += struct.pack("<IIIHHHBBBBH8x", 10 + k, hdr + len(blobs), len(blob), 64, 64, 64, FMT_4444, 7, 1, 0, 0)
        blobs += blob + bytes(-len(blob) % 32)
    pak = b"DCBM" + struct.pack("<I", len(books)) + rows
    return pak + bytes(hdr - len(pak)) + blobs


class Converter(unittest.TestCase):
    def test_a_cleaned_base_stays_opaque_at_runtime(self):
        got = lambda text, **kw: runtime_opaque(text, "a10", 5, table=(5, 6), **kw)
        self.assertTrue(got(CONV, clean=(5,)), "a10 base cleaned by the normal map rule")
        self.assertTrue(got(CONV, relief=(5,)), "a10 base with the baked relief: as before")
        self.assertFalse(runtime_opaque(CONV, "a10", 6, table=(5, 6), clean=(5,)), "an a10 picture the rule did not clean keeps its decided format")
        self.assertTrue(runtime_opaque(CONV, "d40", 6, table=(5, 6)), "other maps: unchanged")

    def test_the_cleaning_loop_records_the_base(self):
        a = CONV.index("    CLEAN_BASES.clear()\n    for base_index in")
        loop = CONV[a:CONV.index("    print(f\"  {len(RELIEF_FROM_BUMP)} metal bitmaps", a)]
        self.assertRegex(loop, r"del RELIEF_FROM_BUMP\[base_index\]\n\s+CLEAN_BASES\.add\(base_index\)")
        self.assertIn("\nCLEAN_BASES = set()\n", CONV)

    def test_mutations(self):
        cut = CONV.replace(" or tag_index in CLEAN_BASES)", ")")
        self.assertNotEqual(cut, CONV)
        self.assertFalse(runtime_opaque(cut, "a10", 5, table=(5,), clean=(5,)))   # without the clause the cleaned base falls to the alpha test: ARGB4444
        gone = CONV.replace("        CLEAN_BASES.add(base_index)", "        pass")
        self.assertNotEqual(gone, CONV)
        self.assertNotRegex(gone, r"del RELIEF_FROM_BUMP\[base_index\]\n\s+CLEAN_BASES\.add\(base_index\)")


class Shipped(unittest.TestCase):
    def test_the_checker_finds_an_opaque_picture(self):
        pak = synthetic_pak([0xF, 0x3])
        self.assertEqual([10], opaque_4444(pak))                       # tag 10 is opaque, tag 11 has alpha
        self.assertEqual([10, 11], opaque_4444(pak, table=frozenset({11})))   # a table tag counts as opaque too
        src = inspect.getsource(opaque_4444).replace("n == 0xF", "n == 0xE")
        ns = {"struct": struct, "FMT_4444": FMT_4444, "F_VQ": F_VQ}
        exec(src, ns)
        self.assertEqual([], ns["opaque_4444"](pak))                    # mutation: a wrong mask misses it

    def test_no_pak_bakes_an_opaque_picture_as_argb4444(self):
        build, bad, seen = ROOT / "assets_build", {}, 0
        for pak in sorted(build.glob("*/bitmaps.pak")):
            seen += 1
            table = frozenset()
            runtime = ROOT / "tools" / "assets" / "opaque_runtime" / (pak.parent.name + ".json")
            if runtime.is_file():
                data = json.loads(runtime.read_text(encoding="utf-8"))
                table = frozenset(data.get("tags", [])) | frozenset(data.get("tier_b_ok", []))
            names = {e["tag"]: e["name"] for e in json.loads((pak.parent / "bitmaps.json").read_text(encoding="utf-8"))}
            hit = opaque_4444(pak.read_bytes(), table)
            if hit:
                bad[pak.parent.name] = sorted(names.get(t, str(t)) for t in hit)
        if not seen:
            self.skipTest("no baked assets here")
        self.assertEqual({}, bad, "ARGB4444 on a picture that is opaque at runtime: rebake the map's bitmaps (her rule 2026-11-22)")


class FitRow(unittest.TestCase):
    def test_the_fit_names_what_it_gives_up(self):
        a = LEVEL.index("static int fit_shrink_one(void) {")
        body = LEVEL[a:LEVEL.index("\n}\n", a)]
        row = 'if (fit_rows < FIT_ROWS_MAX && !cinema_mode) {'
        self.assertIn(row, body)
        self.assertIn('printf("VRAM LEDGER: fit %s %lu -> %lu px, %lu -> %lu B\\n"', body)
        self.assertIn("fit_rows++;", body)
        self.assertIn("asset_tag_name(e->tag)", body)
        self.assertIn("#define FIT_ROWS_MAX 8u", LEVEL)
        self.assertEqual(2, LEVEL.count("fit_levels = fit_saved = fit_rows = 0;"))      # both loads reset the count
        self.assertEqual(1, len(re.findall(r"VRAM LEDGER: fit ", LEVEL)))               # one place prints it: never in a frame
        self.assertNotIn(row, body.replace(row, "if (!cinema_mode) {"))                 # mutation: without the cap the pin is gone


if __name__ == "__main__":
    unittest.main()
