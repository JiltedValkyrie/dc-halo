"""F-GDEMU-COVER: tools/gdemu_cover.py scales the region's box art to openMenu's 256 x 256 box and 128 x 128 icon, backs up GDMENU Card Manager's
three menu databases before it writes, never writes from a missing or empty base, and keeps every other disc's entry. Also the launcher's
two helpers (finding menu_data, running the tool). Synthetic pictures and databases only: no Card Manager, no art from assets_editable."""
import importlib.util
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


cover = load("gdemu_cover", ROOT / "tools/gdemu_cover.py")
OTHER = "T1234N"   # another disc's entry the Card Manager already holds
NA_KEY, EU_KEY = cover.DISC_KEYS["NA"], cover.DISC_KEYS["EU"]


def picture(path, size=1080, mode="RGB"):
    from PIL import Image
    im = Image.new(mode, (size, size))
    im.putdata([((x * 7) & 255, (y * 3) & 255, (x ^ y) & 255) + ((255,) if mode == "RGBA" else ()) for y in range(size) for x in range(size)])
    im.save(path)
    return path


def bases(folder, entries=True):
    """The three databases with OTHER in each (or with no entries)."""
    folder.mkdir(parents=True, exist_ok=True)
    for name, chunk in (("BOX_EX.DAT", 32 + 256 * 256 * 2), ("ICON_EX.DAT", 32 + 128 * 128 * 2), ("META.DAT", 384)):
        (folder / name).write_bytes(cover.dat_bytes(chunk, {OTHER: bytes([7]) * chunk} if entries else {}))
    return {n: (folder / n).read_bytes() for n in cover.FILES}


class Picture(unittest.TestCase):
    def test_lanczos_to_box_and_icon(self):
        from PIL import Image
        with tempfile.TemporaryDirectory() as d:
            src = picture(Path(d) / "a.png")
            for side in (256, 128):
                img = cover.scaled(src, side)
                self.assertEqual((img.size, img.mode), ((side, side), "RGB"))
                with Image.open(src) as im:
                    self.assertEqual(img.tobytes(), im.convert("RGB").resize((side, side), Image.LANCZOS).tobytes())

    def test_transparency_lies_on_black_and_a_non_square_picture_is_refused(self):
        from PIL import Image
        with tempfile.TemporaryDirectory() as d:
            clear = Path(d) / "clear.png"
            Image.new("RGBA", (64, 64), (255, 255, 255, 0)).save(clear)
            self.assertEqual(cover.scaled(clear, 16).getextrema(), ((0, 0), (0, 0), (0, 0)))
            wide = Path(d) / "wide.png"
            Image.new("RGB", (64, 32)).save(wide)
            with self.assertRaises(cover.CoverError):
                cover.scaled(wide, 16)

    def test_pvr_layout(self):
        from PIL import Image
        img = Image.new("RGB", (128, 128), (0, 0, 0))
        img.putpixel((1, 0), (255, 0, 0))
        blob = cover.to_pvr(img)
        self.assertEqual(len(blob), 32 + 128 * 128 * 2)
        self.assertEqual(blob[:4] + blob[16:20], b"GBIXPVRT")
        self.assertEqual((blob[24], blob[25]), (1, 1))                               # RGB565, square twiddled
        self.assertEqual(struct.unpack_from("<HH", blob, 28), (128, 128))
        self.assertEqual(cover.twiddle_index(1, 0), 2)                                # x's lowest bit sits above y's
        self.assertEqual(struct.unpack_from("<H", blob, 32 + 2 * 2)[0], 0xF800)


class Write(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        d = Path(self.tmp.name)
        self.src, self.menu, self.back = d / "art", d / "menu_data", d / "backup"
        self.src.mkdir()
        picture(self.src / "halo-box-art-NA.png", 512)

    def tearDown(self):
        self.tmp.cleanup()

    def run_cover(self, stamp="1"):
        return cover.write_cover("na", self.menu, self.back, self.src, stamp)

    def test_backup_first_then_every_entry_kept(self):
        old = bases(self.menu)
        report = self.run_cover()
        for name in cover.FILES:
            self.assertEqual((self.back / "1" / name).read_bytes(), old[name])          # the backup is the old file, byte for byte
            chunk, entries = cover.dat_parse((self.menu / name).read_bytes(), name)
            self.assertEqual(list(entries), [OTHER, NA_KEY])
            self.assertEqual(entries[OTHER], cover.dat_parse(old[name], name)[1][OTHER])   # the other disc's entry untouched
            self.assertFalse((self.menu / (name + ".new")).exists())
        box = cover.dat_parse((self.menu / "BOX_EX.DAT").read_bytes(), "BOX_EX.DAT")[1][NA_KEY]
        self.assertEqual(box, cover.to_pvr(cover.scaled(self.src / "halo-box-art-NA.png", 256)))
        meta = cover.dat_parse((self.menu / "META.DAT").read_bytes(), "META.DAT")[1][NA_KEY]
        self.assertEqual(meta[:2], bytes([1, 35]))                                     # one player, 35 blocks
        self.assertIn("Rebuild the card's menu", report[-1])

    def test_a_second_write_replaces_this_disc_only_and_keeps_its_meta(self):
        bases(self.menu)
        self.run_cover("1")
        meta = bytearray(cover.dat_parse((self.menu / "META.DAT").read_bytes(), "META.DAT")[1][NA_KEY])
        meta[8:12] = b"Mine"                                                          # the player's own description in the Card Manager
        chunk, entries = cover.dat_parse((self.menu / "META.DAT").read_bytes(), "META.DAT")
        entries[NA_KEY] = bytes(meta)
        (self.menu / "META.DAT").write_bytes(cover.dat_bytes(chunk, entries))
        picture(self.src / "halo-box-art-NA.png", 300)
        self.run_cover("1")                                                           # the same stamp again: a new folder, the old backup untouched
        self.assertTrue((self.back / "1-2" / "BOX_EX.DAT").is_file())
        for name in cover.FILES:
            self.assertEqual(len(cover.dat_parse((self.menu / name).read_bytes(), name)[1]), 2)
        self.assertEqual(cover.dat_parse((self.menu / "META.DAT").read_bytes(), "META.DAT")[1][NA_KEY][8:12], b"Mine")

    def test_missing_or_empty_base_writes_nothing(self):
        bases(self.menu)
        (self.menu / "ICON_EX.DAT").unlink()
        before = {n: (self.menu / n).read_bytes() for n in ("BOX_EX.DAT", "META.DAT")}
        with self.assertRaises(cover.CoverError):
            self.run_cover()
        self.assertEqual({n: (self.menu / n).read_bytes() for n in before}, before)
        self.assertFalse(self.back.exists())
        bases(self.menu, entries=False)
        with self.assertRaises(cover.CoverError):
            self.run_cover()
        self.assertFalse(self.back.exists())

    def test_a_bad_picture_or_region_fails_before_the_backup(self):
        old = bases(self.menu)
        with self.assertRaises(cover.CoverError) as no_art:
            cover.write_cover("EU", self.menu, self.back, self.src, "1")   # no EU picture here (a fresh clone has none)
        for text in (str(self.src), "halo-box-art-NA.png", "halo-box-art-EU.png", "halo-box-art-JP.png"):
            self.assertIn(text, str(no_art.exception))                     # the message names the folder and all three files
        with self.assertRaises(cover.CoverError):
            cover.write_cover("US", self.menu, self.back, self.src, "1")
        self.assertFalse(self.back.exists())
        self.assertEqual({n: (self.menu / n).read_bytes() for n in cover.FILES}, old)

    def test_each_region_writes_under_its_own_disc(self):
        """NA and EU sit side by side on one card; JP (no disc of its own yet) replaces the NA cover under HALODCE001."""
        bases(self.menu)
        for region, size in (("EU", 400), ("JP", 300)):
            picture(self.src / f"halo-box-art-{region}.png", size)
        box = lambda: cover.dat_parse((self.menu / "BOX_EX.DAT").read_bytes(), "BOX_EX.DAT")[1]
        pvr = lambda region: cover.to_pvr(cover.scaled(self.src / f"halo-box-art-{region}.png", 256))
        cover.write_cover("NA", self.menu, self.back, self.src, "1")
        cover.write_cover("EU", self.menu, self.back, self.src, "2")
        self.assertEqual(box(), {OTHER: box()[OTHER], NA_KEY: pvr("NA"), EU_KEY: pvr("EU")})
        for name in cover.FILES:
            self.assertEqual(list(cover.dat_parse((self.menu / name).read_bytes(), name)[1]), [OTHER, NA_KEY, EU_KEY])
        cover.write_cover("JP", self.menu, self.back, self.src, "3")
        self.assertEqual((box()[NA_KEY], box()[EU_KEY]), (pvr("JP"), pvr("EU")))

    def test_the_keys_are_the_discs_product_numbers(self):
        self.assertEqual(cover.DISC_KEYS, {"NA": "HALODCE001", "EU": "HALODCE002", "JP": "HALODCE001"})
        self.assertIn('-s "HALODCE001"', (ROOT / "Makefile").read_text(encoding="utf-8"))   # the US disc
        self.assertIn("HALODCE002", (ROOT / "docs/BUILDS.md").read_text(encoding="utf-8"))   # the EU copy, packed again with its own number


class LauncherHelpers(unittest.TestCase):
    launcher = load("cover_launcher", ROOT / "launcher/launcher.py")

    def test_menu_data_from_the_card_manager_or_menu_data_itself(self):
        L = self.launcher
        with tempfile.TemporaryDirectory() as d:
            md = Path(d) / "GDMENU" / "tools" / "openMenu" / "menu_data"
            md.mkdir(parents=True)
            self.assertEqual(L.gdmenu_menu_data(Path(d) / "GDMENU"), md)
            self.assertEqual(L.gdmenu_menu_data(f'"{md}"'), md)
            self.assertIsNone(L.gdmenu_menu_data(d))
            self.assertIsNone(L.gdmenu_menu_data(""))
        self.assertEqual(L.COVER_REGIONS[0], "NA")                                     # the default pick
        self.assertIn("GDEMU_COVER", L.OPTION_KEYS)
        self.assertNotIn("GDMENU_DIR", L.KEYS)                                         # no settings row, no doctor line

    def test_runs_the_tool_with_the_build_python_and_a_backup_in_the_output_folder(self):
        L, seen = self.launcher, []
        ok, text = L.write_gdemu_cover({"DC_OUT": "outdir"}, "JP", Path("md"),
                                       run=lambda argv, **kw: (seen.append((argv, kw)), SimpleNamespace(returncode=0, stdout="done\n", stderr=""))[1])
        argv, kw = seen[0]
        self.assertEqual((ok, text), (True, "done"))
        self.assertEqual(argv[0], L.build_python())
        self.assertEqual(argv[2:], ["--region", "JP", "--menu-data", "md", "--backup", str(Path("outdir") / "gdemu-cover-backup")])
        self.assertTrue(kw["capture_output"])
        ok, text = L.write_gdemu_cover({}, "NA", Path("md"), run=lambda argv, **kw: SimpleNamespace(returncode=1, stdout="", stderr="Cover not written: x"))
        self.assertEqual((ok, text), (False, "Cover not written: x"))
        ok, _ = L.write_gdemu_cover({}, "NA", Path("md"), run=lambda argv, **kw: (_ for _ in ()).throw(subprocess.TimeoutExpired("py", 120)))
        self.assertFalse(ok)


if __name__ == "__main__":
    unittest.main()
