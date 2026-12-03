"""#470 (her 2026-11-23, real DC), the lights half: a floor light under thrown / landed grenades (the Covenant bolts' additive floor quad, the projectile tag's colour), a light when a grenade goes off (the
ligh tags' colours, radius 10 wu, 45 / 30 ticks), the player's gunfire floor quad (one byte a quality preset) and the nearest shooter's muzzle light in the one bump slot (any owner). Each pin is a function of the
source text; the mutations at the end run the same pin over a damaged copy.
Run: python -m unittest tests.test_grenade_lights_470"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
MENU_H = (ROOT / "src" / "menu.h").read_text(encoding="utf-8")


def block(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


def campaign_only(text, at):
    """True when `at` sits inside an open `#if !DCE_MULTIPLAYER` (the campaign ELF's code; the MP ELF has the #else stubs or nothing there)."""
    stack = []
    for m in re.finditer(r"^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)\b(.*)$", text[:at], re.M):
        word, rest = m.group(1), m.group(2).strip()
        if word in ("if", "ifdef", "ifndef"):
            stack.append(word == "if" and rest.startswith("!DCE_MULTIPLAYER"))
        elif word == "else" and stack:
            stack[-1] = False   # the #else of a campaign-only #if is the MP side; any other #else is not the campaign gate
        elif word == "endif" and stack:
            stack.pop()
    return any(stack)


def floor_pin(level):
    """Three slots, grenades join the bolts and needles, one trace a slot, one quad sender."""
    fn = block(level, "static void draw_plasma_floor(void) {", "\nstatic pvr_ptr_t shadow_upload(")
    return all(x in level for x in ("#define PLASMA_FLOOR_SLOTS 3", "plasma_floor[PLASMA_FLOOR_SLOTS];")) and all(x in fn for x in (
        "d->render_class == WPN_RENDER_GRENADE && d->light_rgb565", "!needle && !grenade &&", "floor_quad_send(plasma_floor[i].quad, plasma_floor[i].colour);",
        "blast_floors_draw();", "fire_floor_draw();", "coll_trace(p->pos,end,0,&hit)"))


def blast_pin(level):
    """The ligh tags: frag orange linear 45, plasma cyan late 30, radius 10; the blast follows the grenade definitions only."""
    return all(x in level for x in (
        "{ { 1.0f, 0.808f, 0.357f }, 10.0f, 45, 0, BLAST_FLOOR_HALF },", "{ { 0.525f, 0.953f, 0.976f }, 10.0f, 30, 1, BLAST_FLOOR_HALF },",
        "int kind = g0 && def == g0->projectile_def ? 0 : g1 && def == g1->projectile_def ? 1 : -1;", "if (kind < 0) return;",
        "blast_light_note(id & ~GP_EXPLOSION_SKULL,pos,(id & GP_EXPLOSION_SKULL)!=0u);", "#define blast_light_note(def, pos, skull) ((void)0)"))


def preset_pin(level, menu_h):
    """Performance and Balanced ON, Fidelity and Xtreme OFF, a custom mix follows Balanced: VIDEO_PRESETS + 1 bytes."""
    m = re.search(r"muzzle_floor_by_preset\[VIDEO_PRESETS \+ 1\] = \{ ([0-9, ]+) \};", level)
    return bool(m) and [int(x) for x in m.group(1).split(",")] == [1, 1, 0, 0, 1] and "#define VIDEO_PRESETS 4" in menu_h \
        and "muzzle_floor_on = muzzle_floor_by_preset[video_preset_of(video)];" in level


class Floor(unittest.TestCase):
    def test_grenades_share_the_bolts_slots(self):
        self.assertTrue(floor_pin(LEVEL))
        self.assertFalse(floor_pin(LEVEL.replace("#define PLASMA_FLOOR_SLOTS 3", "#define PLASMA_FLOOR_SLOTS 2")))   # mutation
        self.assertFalse(floor_pin(LEVEL.replace("d->render_class == WPN_RENDER_GRENADE && d->light_rgb565", "0")))   # mutation: no grenade candidate

    def test_one_quad_sender_four_vertices(self):
        fn = block(LEVEL, "static int floor_quad_send(", "\n}\n")
        self.assertIn("verts_left -= 4; frame_vertices += 4; frame_triangles += 2;", fn)
        self.assertIn("if (!sun_tex_ready()) return 0;", fn)   # the shared 2 KB sun texture: VRAM 0
        self.assertIn("q[k][2] < near_z || q[k][2] > FAR_Z", fn)


class Blast(unittest.TestCase):
    def test_tags_and_hook(self):
        self.assertTrue(blast_pin(LEVEL))
        self.assertFalse(blast_pin(LEVEL.replace("10.0f, 45, 0, BLAST_FLOOR_HALF }", "10.0f, 30, 0, BLAST_FLOOR_HALF }")))   # mutation: the frag's duration
        self.assertFalse(blast_pin(LEVEL.replace("if (kind < 0) return;", "")))   # mutation: every projectile would flash

    def test_two_lights_one_trace_each(self):
        self.assertIn("#define BLAST_LIGHTS_MAX 2", LEVEL)
        fn = block(LEVEL, "static void blast_light_note(unsigned def, const float pos[3], int skull) {", "\n}\n")
        self.assertEqual(1, fn.count("coll_trace("))
        self.assertIn("#define BLAST_FLOOR_HALF 6.0f", LEVEL)   # Gouache 2026-11-23: half strength at 3 wu, dark by 6 wu (was 3 wu half size, a flat sheet)
        self.assertIn("#define BLAST_FLOOR_LEVEL 0.4f", LEVEL)   # the peak that keeps a bright floor's pattern (Gouache: 0.4)
        self.assertIn("#define BLAST_CORE_HALF 1.5f", LEVEL)   # the hot centre: a second small sun quad
        self.assertIn("#define BLAST_CORE_LEVEL 0.2f", LEVEL)
        self.assertIn("floor_quad_send(b->core,", LEVEL)
        self.assertIn("floor_quad_at(c, hit.normal, BLAST_CORE_HALF, b->core);", LEVEL)
        self.assertIn("if (cinema_mode) return;", fn)   # no light in a cutscene

    def test_objects_and_frame_lights_read_it(self):
        for fn_name, needle in (("static void muzzle_glow_object(const float c[3], float r, objlight_lighting_t *L, float gain) {", "blast_level(b)"), ("static int muzzle_reaches(const float c[3], float r) {", "blast_level(b)"), ("static void muzzle_lights_push(void) {", "dynlight_frame_push(&dyn_frame, &l, cam);")):
            fn = block(LEVEL, fn_name, "\n}\n")
            self.assertIn("BLAST_LIGHTS_MAX", fn, fn_name)
            self.assertIn(needle, fn, fn_name)

    def test_never_in_the_bump_pass_or_mp(self):
        fn = block(LEVEL, "static void torch_muzzle_frame(void) {", "\n}\n")
        self.assertNotIn("blast", fn)   # the keep pool is 3.5 wu: a 10 wu light would grow the cell cut
        a = LEVEL.index("static void blast_light_note(unsigned def")
        self.assertLess(LEVEL.rindex("#if !DCE_MULTIPLAYER", 0, a), a)   # inside the campaign-only light region (the MP build has a stub)


class PlayerFire(unittest.TestCase):
    def test_one_byte_a_preset(self):
        self.assertTrue(preset_pin(LEVEL, MENU_H))
        self.assertFalse(preset_pin(LEVEL.replace("{ 1, 1, 0, 0, 1 }", "{ 1, 1, 1, 0, 1 }"), MENU_H))   # mutation: Fidelity on

    def test_the_quad(self):
        fn = block(LEVEL, "static void fire_floor_draw(void) {", "\n}\n")
        self.assertIn("muzzle_lights[k].owner == -1 && gameplay.tick - muzzle_lights[k].tick <= 1u", fn)   # the player's shot tick and the next (the light's own life)
        self.assertEqual(1, fn.count("coll_trace("))   # one trace a tick, cached per tick
        self.assertIn("fire_floor_tick != gameplay.tick", fn)
        self.assertIn("player_vehicle >= 0", fn)
        # a higher preset never shows less light than Performance: the quad is off only where the bump pass carries the muzzle
        self.assertIn("if ((!muzzle_floor_on && bump_carries_muzzle) || player_vehicle >= 0 || gameplay.player.dead) return;", fn)
        # torch_bump_map exists only under #if TORCH_BUMP (the MULTIPLAYER ELF is TORCH_BUMP 0, src/pvr_fx.h): the read is guarded, else 0
        self.assertIn("#if TORCH_BUMP\n    const int bump_carries_muzzle = torch_bump_map;", fn)
        self.assertIn("#else\n    const int bump_carries_muzzle = 0;\n#endif", fn)
        self.assertEqual(1, fn.count("torch_bump_map"))   # no other read in the function
        self.assertNotIn("if (!muzzle_floor_on ||", fn)   # mutation: the plain byte test back
        self.assertLess(LEVEL.index("static int torch_bump_map;"), LEVEL.index("static void fire_floor_draw(void) {"))
        self.assertIn("#define MUZZLE_FLOOR_LEVEL 0.35f", LEVEL)


class BumpSlot(unittest.TestCase):
    def test_any_owner_one_light(self):
        fn = block(LEVEL, "static void torch_muzzle_frame(void) {", "\n}\n")
        self.assertNotIn("m->owner != -1 ||", fn)
        self.assertIn("if (m->owner != -1 && d - muzzle_light_def[m->kind].radius >= TORCH_BUMP_MUZZLE_MAX) continue;", fn)   # a flash no keep-pool cell can take
        self.assertEqual(1, fn.count("torch_mz_w = 1.0f;"))   # the one light slot


class MpFireQuad(unittest.TestCase):
    """F-PLAYER-FIRE-QUAD-MP (her go 2026-11-23, #470): the MP image draws the player's gunfire floor quad on Performance (a match runs the Performance column, byte 1). Only the shooter's light and the quad are in
    the MP ELF; the blast lights, the frame lights, the object folds and the bump pass stay the campaign's."""
    def test_the_shooters_light_and_the_quad_are_in_the_mp_elf(self):
        for needle in ("static void muzzle_light_note(int owner, const float pos[3], unsigned kind) {", "static const struct { float rgb[3], radius; } muzzle_light_def[WPN_TYPES] = {",
                       "static void floor_quad_at(const float c[3], const float n[3], float half, float out[4][3]) {", "static uint32_t light_argb(const float rgb[3], float k) {",
                       "static void fire_floor_draw(void) {", "static const uint8_t muzzle_floor_by_preset[VIDEO_PRESETS + 1]"):
            self.assertFalse(campaign_only(LEVEL, LEVEL.index(needle)), needle)
        self.assertEqual(1, LEVEL.count("static void fire_floor_draw(void) {"))   # no second copy: one definition for both ELFs
        self.assertNotIn("#define fire_floor_draw()", LEVEL)
        self.assertNotIn("#define muzzle_light_note(", LEVEL)

    def test_the_mp_note_keeps_only_the_local_players_shot(self):
        fn = block(LEVEL, "static void muzzle_light_note(int owner, const float pos[3], unsigned kind) {", "\n}\n")
        self.assertIn("#if DCE_MULTIPLAYER\n    if (owner != -1) return;", fn)
        self.assertIn("if (kind >= WPN_TYPES || cinema_mode) return;", fn)
        self.assertIn("static void muzzle_lights_forget(void) { memset(muzzle_lights, 0, sizeof(muzzle_lights)); }", LEVEL)   # the MP stub clears the player's shot at a level start

    def test_the_rest_stays_the_campaigns(self):
        for needle in ("static void blast_light_note(unsigned def, const float pos[3], int skull) {", "static void blast_floors_draw(void) {", "static void muzzle_lights_push(void) {",
                       "static void torch_muzzle_frame(void) {", "static void muzzle_glow_object(const float c[3], float r, objlight_lighting_t *L, float gain) {"):
            self.assertTrue(campaign_only(LEVEL, LEVEL.index(needle)), needle)
        self.assertIn("#else\n#define blast_floors_draw() ((void)0)\n#endif", LEVEL)

    def test_the_byte_is_read_in_both_images(self):
        a = LEVEL.index("muzzle_floor_on = muzzle_floor_by_preset[video_preset_of(video)];")
        self.assertFalse(campaign_only(LEVEL, a))
        self.assertNotIn("#if !DCE_MULTIPLAYER\n    muzzle_floor_on =", LEVEL)

    def test_the_mutation_is_caught(self):
        self.assertTrue(campaign_only("#if !DCE_MULTIPLAYER\nint x;\n", 25))
        self.assertFalse(campaign_only("#if !DCE_MULTIPLAYER\nint x;\n#endif\nint y;\n", 40))
        self.assertFalse(campaign_only("#if !DCE_MULTIPLAYER\nint x;\n#else\nint y;\n#endif\n", 40))   # the MP side of the #else


if __name__ == "__main__":
    unittest.main()
