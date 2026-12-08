"""FEATURE_GAPS F85 (her ruling 2026-10-31): the Chief takes no tier but the low outside a baked cutscene and the viewer ("we don't use any other tiers for him in a30a or any gameplay in-game /
corpse anymore"), and the first person hands' lod0 (our own cut: the tag has one geometry, no Halo LODs) at every preset. The two blobs hold every tier inside one file, so a gameplay load keeps only the tables, the lod0 / lod1 geometry and
the tail (src/model_slim.h). The pure rule is compiled and run on the host; every built map's real Chief and hands blob are sliced and compared byte for byte against the whole blob.
#35 (Lead GO 2026-11-07): every other non-character model keeps lod0 / lod1 and its OBJECT DETAIL tier geometry (MODEL_SLIM_TIER); every built map's whole models.pak is sliced at every tier."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
CHIEF, HANDS = "characters\\cyborg\\cyborg", "characters\\cyborg\\fp\\fp"
CC = shutil.which(os.environ.get("CC", "gcc"))


def body(source, head, tail="\n}\n"):
    i = source.index(head)
    return source[i:source.index(tail, i)]


class Rule(unittest.TestCase):
    exe = None
    tmp = None

    @classmethod
    def setUpClass(cls):
        if not CC:
            return
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "model_slim_test.exe"
        subprocess.run([CC, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests" / "model_slim_test.c"), "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        if cls.tmp:
            cls.tmp.cleanup()

    def test_synthetic_blob(self):
        if not self.exe:
            self.skipTest("host C compiler unavailable")
        result = subprocess.run([str(self.exe)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("model slim ok", result.stdout)

    def test_every_built_maps_chief_and_hands(self):
        """The real blobs: the slice's lod0 / lod1 parts equal the whole blob's byte for byte, every tier row answers lod0, and the saving is the measured one."""
        if not self.exe:
            self.skipTest("host C compiler unavailable")
        built = 0
        for models_json in sorted((ROOT / "assets_build").glob("*/models.json")):
            pak = models_json.parent / "models.pak"
            if not pak.is_file():
                continue
            rows = {row.get("name"): row.get("tag") for row in json.loads(models_json.read_text(encoding="utf-8"))}
            for name, label, freed_min in ((CHIEF, "chief", 190_000), (HANDS, "hands", 70_000)):
                if name not in rows:
                    continue
                result = subprocess.run([str(self.exe), str(pak), str(rows[name]), f"{models_json.parent.name}-{label}"], capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                freed = int(result.stdout.split("(")[1].split(" freed")[0])
                self.assertGreater(freed, freed_min, result.stdout)
                built += 1
        if not built:
            self.skipTest("no built maps (assets_build)")

    def test_every_built_maps_whole_pak_at_every_tier(self):
        """#35 MODEL_SLIM_TIER: every DCMD blob of every built map, at every OBJECT DETAIL tier: the kept parts byte for byte, the loaded tier draws the whole blob's pick, any other tier
        the whole blob's or lod0; the warthog (a version 3 texanim blob) is sliced at Balanced."""
        if not self.exe:
            self.skipTest("host C compiler unavailable")
        built = 0
        for models_json in sorted((ROOT / "assets_build").glob("*/models.json")):
            pak = models_json.parent / "models.pak"
            if not pak.is_file():
                continue
            result = subprocess.run([str(self.exe), str(pak), "all", models_json.parent.name], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout[-2000:] + result.stderr)
            self.assertNotIn("FAIL", result.stdout)
            names = {row.get("tag"): row.get("name") for row in json.loads(models_json.read_text(encoding="utf-8"))}
            for line in result.stdout.splitlines():
                words = line.split()
                if names.get(int(words[2])) == "vehicles\\warthog\\warthog":
                    self.assertEqual(words[5], "v3", line)
                    self.assertGreater(int(words[words.index("t1") + 1]), 100_000, line)   # Balanced frees the warthog's other tiers (209 KB measured 2026-11-07)
            built += 1
        if not built:
            self.skipTest("no built maps (assets_build)")


class Wiring(unittest.TestCase):
    def test_the_header_is_included_and_the_rule_is_the_gameplay_one(self):
        self.assertIn('#include "model_slim.h"', LEVEL)
        self.assertIn("(unsigned)model_slim_wanted(cinema_mode, gallery_on, model_slim_tag(tag)), tag }", body(LEVEL, "static void model_row("))
        self.assertIn('printf("MODEL SLIM: %s %lu -> %lu bytes', body(LEVEL, "static int load_model(model_t *m, const model_row_t *row) {"))   # the serial row a boot reads
        tag = body(LEVEL, "static int model_slim_tag(")
        self.assertIn("if (!strcmp(n, CHIEF_MODEL_NAME) || !strcmp(n, HANDS_MODEL_NAME)) return MODEL_SLIM_LOW;", tag)
        self.assertIn('return strncmp(n, "characters\\\\", 11) && strncmp(n, "outpost\\\\bodies\\\\", 15) ? MODEL_SLIM_TIER : MODEL_SLIM_NONE;', tag)   # characters load whole (play / cine tier rules)
        self.assertIn('m->character = name && (!strncmp(name, "characters\\\\", 11) || !strncmp(name, "outpost\\\\bodies\\\\", 15));', LEVEL)   # the same prefixes
        self.assertIn('#define HANDS_MODEL_NAME "characters\\\\cyborg\\\\fp\\\\fp"', LEVEL)

    def test_the_halo_2_chief_row_is_never_sliced(self):
        row = body(LEVEL, "static void model_row(")
        alt = row[:row.index("const int ka = ")]
        self.assertIn("*row = (model_row_t){ .file = gallery_pak_file, .offset = alt_chief_off, .size = alt_chief_size, .crc = 0, .tier = MODEL_TIER_PAK_NONE };", alt)   # slim field left 0

    def test_load_model_reads_the_slice_and_falls_back_to_the_whole_blob(self):
        load = body(LEVEL, "static int load_model(model_t *m, const model_row_t *row) {")
        self.assertIn("int slimmed = slim_plan_row(row, &slim, &head_n) == 0;", load)
        self.assertIn("model_slim_build(&slim, slim_head, head_n, slim_read, row, m->data) == 0", load)
        self.assertIn("else { free(m->data); m->data = NULL; }", load)   # a failed slice: the whole blob, as before
        self.assertIn("m->slimmed = (uint8_t)slimmed;", load)
        self.assertIn("m->model_crc = slimmed ? 0 :", load)
        plan = body(LEVEL, "static int slim_plan_row(")
        self.assertIn("if (!row->slim || row->tier != MODEL_TIER_PAK_NONE) return -1;", plan)
        self.assertIn("model_slim_plan(slim_head, n, row->size, plan, 0, row->slim == MODEL_SLIM_TIER ? hero_tier : 0u, slim_read, row)", plan)   # no tessellated visor alternatives: the gameplay Chief draws the plain visor; a non-character keeps OBJECT DETAIL's tier
        load = body(LEVEL, "static int load_model(model_t *m, const model_row_t *row) {")
        self.assertIn("if (row->slim == MODEL_SLIM_TIER) { slim_tier_models++; slim_tier_freed += row->size - size; }", load)   # one summary row per load, not one per model (release log quiet)
        self.assertIn('printf("MODEL SLIM TIER: %lu models, %lu KB freed (OBJECT DETAIL tier %u kept)\\n"', body(LEVEL, "static int load_models(const char *name) {"))

    def test_the_plan_is_read_once_for_the_body_size_and_its_load(self):
        """model_row_bytes then load_model plan the same row: the head is read once (one kept plan), a failed read is not kept, and load_model drops the kept plan after use."""
        plan = body(LEVEL, "static int slim_plan_row(")
        self.assertIn("if (slim_last.valid && slim_last.file == row->file && slim_last.offset == row->offset && slim_last.size == row->size) {", plan)
        self.assertIn("slim_last.valid = 0;   /* a failed read is not kept: the next ask reads again */", plan)
        load = body(LEVEL, "static int load_model(model_t *m, const model_row_t *row) {")
        self.assertIn("slim_last.valid = 0;   /* the kept plan serves one load", load)
        self.assertLess(load.index("slim_plan_row(row, &slim, &head_n)"), load.index("slim_last.valid = 0;"))

    def test_the_player_bodys_need_is_the_slices(self):
        self.assertIn("const size_t mesh_bytes = own ? 0 : model_row_bytes(&body_row);", LEVEL)
        self.assertIn("slim_plan_row(row, &plan, &head_n) == 0 ? plan.new_size : row->size", body(LEVEL, "static size_t model_row_bytes("))

    def test_the_chief_draws_the_low_tier_outside_baked_cutscenes_and_the_viewer(self):
        draw = body(LEVEL, "static void draw_models(int translucent) {")
        self.assertIn(": chief_low_only(m) ? MODEL_TIER_PERFORMANCE", draw)
        self.assertIn("static int chief_low_only(const model_t *m) { return m->chief && !cinema_mode && !gallery_on && !m->alt_campaign; }", LEVEL)

    def test_the_first_person_hands_are_low_at_every_preset(self):
        view = body(LEVEL, "static void draw_viewmodel(int translucent) {")
        self.assertIn("if (!translucent) fp_arms_tier = MODEL_TIER_PERFORMANCE;", view)
        self.assertNotIn("frame_far_arms_low ? MODEL_TIER_PERFORMANCE : hero_tier", LEVEL)
        frame = body(LEVEL, "static void frame_far_frame(void) {")
        self.assertNotIn("arms_cost_us", frame)
        self.assertNotIn("frame_far_cost(armsmodel", LEVEL)

    def test_baked_cutscenes_load_their_own_full_tiers(self):
        """cinema_mode is set before a scene's loads (play_campaign_scene), so model_row hands the whole blob to the scene actor's Chief."""
        scene = body(LEVEL, "static int play_campaign_scene(unsigned scene,const video_t *video) {", "\nstatic ")
        self.assertIn("cinema_mode=1;", scene)
        self.assertLess(scene.index("cinema_mode=1;"), scene.index("unload_assets();"))


if __name__ == "__main__":
    unittest.main()
