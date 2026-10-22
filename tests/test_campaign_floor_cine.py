"""campaign_floor counts a map's cutscene bins only where level.c keeps them resident (a10).

OpenCE has no equivalent (the cutscene data is a Dreamcast package). src/level.c level_campaign: `map_has_cinematics && MAP_A10 ? cinematic_load : cinematic_unload` at the
level start, a CAMP_MOVIE event on another map loads cinematics.bin and `if(map_current()!=MAP_A10) cinematic_unload()` frees it after the scene. c40's cinematics.bin +
cinematic_paths.bin + cinematic_vpaths.bin are 48,236 B that the gameplay floor must not count (docs: c40_b 11.040 -> 10.994 MiB)."""
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_floor as cf  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


class CampaignFloorCinematicBins(unittest.TestCase):
    def make(self, root, name):
        camp = Path(root) / "campaign"
        camp.mkdir()
        sizes = {"ai.bin": 100, "cameras.bin": 10, "cinematics.bin": 1000, "cinematic_paths.bin": 200, "cinematic_vpaths.bin": 30, f"{name}.dccp": 5000}
        for file, size in sizes.items():
            (camp / file).write_bytes(b"\0" * size)
        (camp / "cinematic_anims.pak").write_bytes(b"\0" * 9999)   # not *.bin: never counted
        return Path(root)

    def test_a10_keeps_its_cutscene_bins_resident(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(cf.campaign_resident_bytes(self.make(tmp, "a10"), "a10"), 100 + 10 + 1000 + 200 + 30 + 5000)

    def test_another_map_does_not_count_them(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(cf.campaign_resident_bytes(self.make(tmp, "c40"), "c40"), 100 + 10 + 5000)

    def test_only_a10_is_listed_and_the_loader_agrees(self):
        self.assertEqual(cf.CINEMATIC_RESIDENT_MAPS, ("a10",))
        # level start: a10 loads its movies, any other map unloads them
        self.assertRegex(LEVEL, r"if\(map_has_cinematics\(map_current\(\)\) && map_current\(\)==MAP_A10\) \{[^}]*cinematic_load\(NULL\)[^}]*\} else cinematic_unload\(\);")
        # a movie on another map: loaded when no scene is resident, freed after it
        self.assertRegex(LEVEL, r"if\(!cinematic_scene_count\(\)\) \{[^}]*cinematic_load\(NULL\)")
        self.assertRegex(LEVEL, r"if\(map_current\(\)!=MAP_A10\) cinematic_unload\(\);")

    def test_cinematic_bins_named_in_the_loader(self):
        text = (ROOT / "src/cinematic.c").read_text(encoding="utf-8", errors="replace") if (ROOT / "src/cinematic.c").exists() else ""
        for name in cf.CINEMATIC_BINS:
            self.assertIn(name, text.replace("%s/campaign/", ""))


if __name__ == "__main__":
    unittest.main()
