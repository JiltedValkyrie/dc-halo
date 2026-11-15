"""#372 (her b12, d20_hangar: 'Texture upload failed: tag 125, 23 KB, 185 KB VRAM free', twice): the Chief's armour mask (the multipurpose RED, data index 0xF0)
uploaded on first sight in play, where a fragmented pool refuses it, because the shrink-and-retry ladder (the P0 loop in texture_for_scope) runs only while loading_textures.
The mask now loads with the actor maps in preload_model_textures (campaign only), inside the load."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class ChiefMaskPreload(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        self.helper = body(self.level, "static int chief_mask_entry(const model_t *m, unsigned shader) {")
        self.preload = body(self.level, "static void preload_model_textures(int heroes_only) {")

    def test_the_gate_is_cine_armour_mask_ons_data_check(self):
        gate = body(self.level, "static int cine_armour_mask_on(const model_t *m, int shader) {")
        self.assertIn("ev->min_level == ENV_LEVEL_FULL && ev->mask >= 0 && ev->tex >= 0 && m->kind[shader] == 0", gate)
        self.assertIn("ev->min_level == ENV_LEVEL_FULL && ev->mask >= 0 && ev->tex >= 0 && m->kind[shader] == 0", self.helper)
        self.assertIn("if (!m->chief || !m->env || shader >= m->shaders) return -1;", self.helper)

    def test_campaign_only(self):
        self.assertRegex(self.helper, r"#if DCE_MULTIPLAYER\s+\(void\)m; \(void\)shader;\s+return -1;\s+#else")

    def test_the_loop_has_a_fourth_slot_kind(self):
        self.assertIn("for(unsigned slot=0;slot<4u*models[i].shaders;slot++)", self.preload)
        self.assertIn("slot<3u*models[i].shaders ? (models[i].env ? env_texture(&models[i].env[shader], env_resident_level()) : -1) :", self.preload)
        self.assertIn("chief_mask_entry(&models[i], shader);", self.preload)
        self.assertNotIn("slot<3u*models[i].shaders;slot++", self.preload)

    def test_base_detail_and_sphere_slots_unchanged(self):
        self.assertIn("int entry=slot<models[i].shaders ? models[i].tex[shader] :", self.preload)
        self.assertIn("slot<2u*models[i].shaders ? (models[i].detail ? models[i].detail[shader].tex : -1) :", self.preload)
        # the shrink_ok / hull marks stay on the base slot only: the mask is no world map to shrink
        self.assertIn("if(slot<models[i].shaders) { textures[entry].shrink_ok=1;", self.preload)

    def test_every_call_runs_inside_the_load(self):
        """preload_model_textures is called only between loading_textures = 1 and = 0 (the P0 ladder in texture_for_scope needs it)."""
        for m in re.finditer(r"preload_model_textures\((?:0|1)\);", self.level):
            before = self.level[:m.start()]
            on = before.rfind("loading_textures = 1;")
            on2 = before.rfind("loading_textures=1;")
            off = max(before.rfind("loading_textures = 0;"), before.rfind("loading_textures=0;"))
            self.assertGreater(max(on, on2), off, "preload_model_textures outside loading_textures")

    def test_the_ladder_it_relies_on_is_there(self):
        tf = body(self.level, "static gpu_texture *texture_for_scope(int entry, int scope) {")
        self.assertIn("for (int guard = 0; !t->mem && loading_textures && entries[entry].fmt != TEX_FMT_BUMP && guard < 16 && fit_shrink_one(); guard++)", tf)


if __name__ == "__main__":
    unittest.main()
