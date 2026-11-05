"""F-CINE-BANSHEE-AUDIO-SCENE (2026-11-05): the Banshees of a baked scene play the engine and contrail loops the map's vehicle palette gives their model.
The numbers (vehsound_sample_path, vehsound_track_ship) are host tested in tests/vehsound_test.c; this file pins the glue in src/level.c.
Run: python -m unittest tests.test_cine_ship_audio"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


def body(src, signature):
    """The text of a top level function from its signature line to the closing brace at column 0."""
    start = src.index(signature)
    return src[start:src.index("\n}\n", start) + 3]


class SceneShipGlue(unittest.TestCase):
    level = read("src/level.c")
    sound = read("src/vehsound.c")
    header = read("src/vehsound.h")

    def test_the_state_lives_in_the_scene_half_of_the_ribbon_union(self):
        union = self.level[self.level.index("static union {\n    struct { wing_trail_t trail"):self.level.index("} wing_mem;")]
        self.assertIn("cine_ship_t ship[CINE_SHIP_MAX];", union)
        self.assertIn("#define cine_ship wing_mem.cine.ship", self.level)
        self.assertIn('_Static_assert(sizeof(wing_mem.cine) <= sizeof(wing_mem.gp)', self.level)   # the union is the whole cost: BSS 0
        self.assertEqual(len(re.findall(r"^static cine_ship_t cine_ship\b", self.level, re.M)), 0)   # no table of its own

    def test_only_a_banshee_with_a_palette_row_matches(self):
        f = body(self.level, "static int cine_ship_type(uint32_t model_tag) {")
        self.assertIn("vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER", f)
        self.assertIn("model_tag == model_tag", f)
        self.assertIn("t < VEHICLE_TYPES_MAX", f)

    def test_the_frame_step_skips_hidden_and_non_vehicles_and_drops_unseen(self):
        f = body(self.level, "static void cine_ship_update(const cinematic_frame_t *frame) {")
        self.assertIn("a->kind != 2 || pl->hidden", f)
        self.assertIn("vehsound_track_ship(&c->track, pl->pos, tick, vehicle_defs.types[type].max_fwd);", f)
        self.assertIn("if (!seen[k]) cine_ship[k].track.live = 0;", f)
        self.assertIn("frame->elapsed * 30.0f", f)

    def test_the_sources_use_this_frames_placement_and_a_free_serial(self):
        f = body(self.level, "static void vehicle_sound_frame(float dt) {")
        i = f.index("if (cinema_mode)")
        block = f[i:f.index("ambient_view_t view;", i)]
        self.assertIn("0x10000000u | c->object", block)
        self.assertIn("forward[3] = { pl->r[0], pl->r[3], pl->r[6] }", block)
        self.assertIn("memcpy(s->r, pl->r, sizeof(s->r));", block)
        self.assertIn("vehsound_sample_path(&vehicle_defs.types[c->type], forward, c->track.vel, 1, &s->in);", block)
        self.assertIn("count < VEHSND_MAX_SOURCES", block)
        for used in ("0x80000000u", "0x40000000u", "0x20000001u"):   # machine, actor, horn serials
            self.assertNotIn(used, block)

    def test_the_vehicle_table_is_read_for_a_scene_with_a_banshee(self):
        enter = body(self.level, "static void cinematic_ambience_enter(unsigned scene,unsigned bsp,const char *bsp_name) {")
        self.assertIn("if(cinema_devices || cine_scene_has_ship(scene,bsp))", enter)
        self.assertIn("cinematic_ambience_enter(scene,frame->bsp,bsp_name)", self.level)
        has = body(self.level, "static int cine_scene_has_ship(unsigned scene, unsigned bsp) {")
        self.assertIn("cinematic_model_tags(scene, bsp, tags, 32)", has)

    def test_the_voices_stop_when_the_last_ship_is_gone(self):
        # review: the frame after the last ship drops still runs vehicle_sound_frame with count 0, so vehsound_update frees the voices (tests/vehsound_test.c: the voice of a scene ship goes at the first update without it)
        self.assertIn("static uint8_t cine_ship_sounding;", self.level)
        f = body(self.level, "static void vehicle_sound_frame(float dt) {")
        self.assertIn("!(cinema_mode && cine_ship_live()) && !cine_ship_sounding) { vehicle_horn_want = 0;", f)   # the gameplay half of the union is never read as a ship
        self.assertIn("    cine_ship_sounding = 0;\n    if (cinema_mode)", f)
        self.assertIn("            cine_ship_sounding = 1;\n        }", f)
        self.assertIn("if(cinema_devices || cine_ship_live() || cine_ship_sounding) PROFILE_JOB(FP_AUDIO, vehicle_sound_frame(dt));", self.level)
        self.assertIn("cinema_devices=0;cine_ship_sounding=0;", self.level)

    def test_the_union_is_full_to_the_byte(self):
        self.assertIn("3 x 40 B = 120 B fill exactly", self.level)
        self.assertIn("#define CINE_SHIP_MAX 3", self.level)

    def test_the_scene_loop_updates_and_clears(self):
        self.assertIn("cinematic_wing_ribbons(frame); cine_ship_update(frame); }", self.level)
        self.assertIn("cinematic_wing_release(); memset(cine_ship,0,sizeof(cine_ship)); }", self.level)   # a failed frame keeps no ship
        # the whole ribbon block, and with it the table, is cleared as the scene starts and as it ends
        self.assertEqual(self.level.count("memset(&wing_mem, 0, sizeof(wing_mem));"), 2)

    def test_the_sampler_is_the_path_branch_of_vehsound_sample(self):
        path = body(self.sound, "void vehsound_sample_path(")
        self.assertIn("o->kinematic = 1;", path)
        self.assertIn("o->speed = o->vel_forward;", path)
        self.assertIn("o->airborne_ticks = 255;", path)
        self.assertIn("o->seat_power[0] = powered ? 1.0f : 0.0f;", path)
        self.assertIn("o->turn_rate_raw = t->turn_rate * (180.0f / 3.14159265f);", path)
        self.assertIn("void vehsound_sample_path(", self.header)
        self.assertIn("void vehsound_track_ship(", self.header)

    def test_no_hypothesis_word_in_the_new_code(self):
        for name, text in (("level.c", self.level[self.level.index("F-CINE-BANSHEE-AUDIO: the Banshees of a baked scene"):self.level.index("static void vehicle_sound_frame(float dt) {")]),
                           ("vehsound.c", self.sound[self.sound.index("void vehsound_sample_path("):self.sound.index("/* update_human_plane_physics")])):
            self.assertNotIn("HYPOTHESIS", text, name)


if __name__ == "__main__":
    unittest.main()
