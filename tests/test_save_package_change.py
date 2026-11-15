"""A save written by another build of a map's package is refused cleanly and the level starts anew (the per-difficulty squads changed every package).

The save header carries the package_id of the build that wrote it (src/savegame.c header: u32 at byte 12), the hash of the .dccp (the DCAM header digest, campaign.c
c->package_id = h.hash). level.c save_apply refuses a save whose package_id, track count or spawn count is not this package's, BEFORE it touches any state;
level_campaign then frees it, sets the loading-screen notice and begins the map at the saved difficulty (tests/test_campaign_integration.py runs that path).
The v0.3.0 fixtures (tests/fixtures/save_v6_map0.bin a10, save_v6_map4.bin b40) still pack and load byte-identically (tests/test_encounter_cap.py); here: their
package_id is not today's a10 / b40 package, so a tester's v0.3.0 save is refused, never applied to the new rows.
Run: python -m unittest tests.test_save_package_change
"""
import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class SavePackageChange(unittest.TestCase):
    def test_save_apply_checks_the_package_first(self):
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = re.search(r"static int save_apply\(const save_t \*s\) \{\n(.*?)\n", source).group(1)
        self.assertIn("s->spawn_count!=campaign_package_spawns(&campaign)", body)   # the first statement: nothing is applied before the check
        self.assertIn("return -1;", body)
        # #391 R2: another build's package resumes only through campaign_resume_remap (tables + live tracks' code), else the same clean refusal
        apply = source[source.index("static int save_apply(const save_t *s) {"):]
        apply = apply[:apply.index("campaign_dynamic_rebuild")]
        self.assertIn("s->package_id!=campaign.package_id || s->script.generation!=campaign.package_id", apply)
        self.assertIn("if(campaign_resume_remap(&campaign,&checkpoint.script,&s->resume)<0) return -1;", apply)
        start = source.index("        if(loaded && save_apply(loaded)<0) {")
        block = source[start:source.index("        if(loaded) {", start)]
        self.assertIn("free(loaded);loaded=NULL;", block)   # the level starts anew, no goto done
        self.assertEqual(block.count("goto done"), 1)   # only the clean-start failure (actor tables), never the stale save itself
        self.assertIn("campaign_begin_state(difficulty)<0) { campaign_fail(", block)
        self.assertIn('"SAVE FROM ANOTHER BUILD: STARTING THE LEVEL FROM THE BEGINNING"', source)

    def test_v030_fixtures_are_not_todays_packages(self):
        for fixture, name in (("save_v6_map0.bin", "a10"), ("save_v6_map4.bin", "b40")):
            package = ROOT / f"assets_build/{name}/campaign/{name}.dccp"
            if not package.is_file():
                self.skipTest(f"{name} not built")
            save = (ROOT / "tests/fixtures" / fixture).read_bytes()
            self.assertEqual(b"HSAV", save[:4])
            saved = struct.unpack_from("<I", save, 12)[0]
            digest = struct.unpack_from("<4s15I", package.read_bytes())[3]
            self.assertNotEqual(saved, digest, f"{fixture} would load into today's {name} package")


if __name__ == "__main__":
    unittest.main()
