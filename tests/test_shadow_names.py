"""OBJECT SHADOWS names and help texts (user 2026-10-22): the WORLD SERIES credit John Brooks asked for stands in the menu help text and the README row."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CREDIT = "Used with permission by John Brooks"


def menu_draw_source():
    """src/menu_draw.c with each MW_HARD_SPACE_S joint read as the space it draws ("John" MW_HARD_SPACE_S "Brooks.": the credit's name never wraps apart)."""
    return (ROOT / "src/menu_draw.c").read_text(encoding="utf-8").replace('" MW_HARD_SPACE_S "', " ")


class CreditTests(unittest.TestCase):
    def test_world_series_credit_in_menu_and_readme(self):
        menu_draw = menu_draw_source()
        start = menu_draw.index("case VROW_OBJECT_SHADOWS:")
        row = menu_draw[start:menu_draw.index("break;", menu_draw.index("snprintf(value, cap", start))]
        notes = [line for line in row.splitlines() if "Body-shaped blue-grey shadows" in line]
        self.assertEqual(len(notes), 1, "the one WORLD SERIES help text (2026-10-25: (LOW) and (HIGH) removed)")
        for line in notes:
            self.assertIn(CREDIT, line)
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        shadows = next(line for line in readme.splitlines() if line.startswith("| Shadows | off,"))
        self.assertIn(CREDIT, shadows)

    def test_value_names(self):
        menu_draw = menu_draw_source()
        for name in ("CHAO", "FAIRY", "ROCKFORT LOW", "ROCKFORT HIGH", "WORLD SERIES"):   # CHAO / ROCKFORT were ITALIAN / FOGGY HILL (her 2026-11-03)
            self.assertIn(f'"{name}"', menu_draw)
        for gone in ("ITALIAN", "FOGGY HILL (LOW)", "FOGGY HILL (HIGH)", "CALIBUR (LOW)", "CALIBUR (HIGH)", "WORLD SERIES (LOW)", "WORLD SERIES (HIGH)", "WORLD SERIES (COLOUR)", "CALIBUR", "YOKOSUKA", "SHADOW MAP LOW", "SHADOW MAP HIGH"):   # user 2026-10-25: one WORLD SERIES; 2026-11-27: CALIBUR is SH4DOW MAP, YOKOSUKA retired; 2026-12-02: SHADOW MAP removed
            self.assertNotIn(f'"{gone}"', menu_draw)


class FairyWiringTests(unittest.TestCase):
    """FAIRY (user 2026-10-22; every visible character within 20 wu since 2026-10-24): the characters' feet are captured in the opaque pass and drawn as two cones on the caster's floor plane."""

    def test_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("#define FAIRY_CASTERS SHADOW_FAIRY_CASTERS", level)
        self.assertIn("#define SHADOW_FAIRY_CASTERS 32", (ROOT / "src/shadow.h").read_text(encoding="utf-8"))
        self.assertIn("shadow_pick_feet(m->node_c, m->node_r, m->nodes", level)
        self.assertIn("fairy_capture(m, pl, placement_order[k].i, dist2)", level)
        draw = level[level.index("static void draw_shadows(void) {"):]
        draw = draw[:draw.index("\n}\n")]
        for text in ("shadow_fairy_choice(shadow_fairy, fairy_rank++, fig_f != NULL)", "shadow_foot_quad(", "shadow_foot_hdr", "fig_f->lit"):
            self.assertIn(text, draw)
        self.assertIn("shadow_fairy = video_shadow_fairy[s];", level)
        self.assertIn("shadow_fairy == 1;", level)   # only FAIRY drops the shadow straight down; FOGGY HILL's blobs lean with the light

    def test_foggy_hill_stands_every_character_on_fairy_cones_and_differs_from_fairy(self):
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertRegex(menu, r"video_shadow_fairy\[VIDEO_SHADOW_COUNT\] = \{ 0, 0, 0, 0, 1, 0, 0, 1, 0, 2, 2, 1, 1, 1, 1, 1, 1 \}")   # both FOGGY HILL values 2; CALIBUR and WORLD SERIES FAIRY beyond the volume range
        self.assertRegex(menu, r"video_shadow_soft\[VIDEO_SHADOW_COUNT\] = \{ 0, 0, 0, 0, 0, 0, 0, 0, 1, 3, 3, 0, 0, 0, 0, 0, 0 \}")   # 13 / 15 / 16: never read since 2026-12-02 (they load as ROCKFORT LOW)
        self.assertRegex(menu, r"video_shadow_soft_actors\[VIDEO_SHADOW_COUNT\] = \{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0 \}")   # FOGGY HILL (HIGH): the nearest 4 in gameplay
        self.assertRegex(menu, r"video_shadow_cap\[VIDEO_SHADOW_COUNT\] = \{ 0, 4, 8, 16, 32, 8, 16, 16, 16, 32, 32, 16, 16, 32, 16, 32, 32 \}")
        shadow_c = (ROOT / "src/shadow.c").read_text(encoding="utf-8")
        self.assertIn("int shadow_fairy_choice(int mode, unsigned rank, int has_feet)", shadow_c)
        draw = menu_draw_source()
        self.assertIn('"Character torso and limbs receive soft self-shadowing that appear in cutscenes. All characters receive FAIRY shadows in addition."', draw)   # ROCKFORT LOW: her words 2026-12-01 (over the length rule, EXECUTIVEACTIONS 2026-11-30)
        self.assertIn('"Character torso and limbs receive soft self-shadowing that appear in cutscenes and in-game for the nearest four actors. All characters receive FAIRY shadows in addition."', draw)   # ROCKFORT HIGH: LOW + the gameplay soft shade for the nearest four (video_shadow_soft_actors 4)
        self.assertIn('"Foot cones to 61 m, up to 8 a character."', draw)   # FAIRY's own text says something else (the long form is the guide)
        self.assertNotIn("SH4DOW-DC Copyright", draw)   # the copyright sits in the credits since 2026-11-03 (Lead ruling A)
        self.assertIn('N("SH4DER-PVR"), N("(Energy Sword/Hologram Glow)"), N("Copyright (c) 2026 Jilted Valkyrie"), N("Collaborator: cypressru"),',
                      (ROOT / "src/credits_text.c").read_text(encoding="utf-8"))
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("**Rockfort low** (after Code: Veronica, Dreamcast-first, soft shadows on the characters in a foggy island): Fairy's cones under every character in view up to 61 m, extra light cones included (up to 8 cones a character within 30 m, one a foot beyond)", readme)
        self.assertIn("that is the only difference from low. The extra light cones (Fairy and both Rockfort values) need lamps", readme)
        self.assertIn("**Rockfort high**: Rockfort low, and in gameplay too", readme)   # her call 2026-11-15: no FIDELITY / XTREME in the player's text
        self.assertIn("| Shadows | Fairy (Rockfort high in cutscenes) | Rockfort low | Rockfort high.", readme)   # two columns since her spec 2026-11-12 (FIDELITY and XTREME removed)
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        self.assertIn("| Shadows | FAIRY | ROCKFORT LOW | ROCKFORT HIGH |", controls)
        self.assertIn("ROCKFORT HIGH (index 9", controls)


class FairyLayerTests(unittest.TestCase):
    """FAIRY's extra cones (user 2026-10-25): one per further light, the farther the fainter. Her tiers (2026-10-25): cones = feet x lights; up to 4 lights a foot
    (8 cones a biped) within half the cone range on FAIRY, FOGGY HILL (HIGH), CALIBUR and WORLD SERIES; FOGGY HILL (LOW) too since her ruling 2026-10-26 (one cone a foot before)."""

    def test_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        shadow_h = (ROOT / "src/shadow.h").read_text(encoding="utf-8")
        for text in ("#define SHADOW_FOOT_LAYERS 4", "#define SHADOW_FOOT_LAYER_GAIN 0.6f", "#define SHADOW_FOOT_LAYER_FAR 0.35f", "#define SHADOW_FOOT_LAYER_COS 0.9659f",
                     "#define SHADOW_FOOT_LAYER_RANGE 10.0f", "#define SHADOW_FOOT_LAYER_FRAME 192u", "#define SHADOW_FOOT_LIGHTS 4", "object_lights.c build_distant_lights :2354-2368", "find_point_light_for_object :1994-2056"):
            self.assertIn(text, shadow_h)
        capture = level[level.index("static void fairy_capture("):]
        capture = capture[:capture.index("\n}\n")]
        for text in ("dynlight_reach_for(lamps, lamp_count, &dyn_set, c, rr, (int)placement, dyn_class_of(m, pl), idx, inten, SHADOW_FOOT_LAYERS + 1)", "idx[i] == dyn_obj_main", "lamp_bake.lights",
                     "shadow_foot_layer_weight(shz_sqrtf(shz_mag_sqr3f(dx, dy, dz)), l->radius)", "dist2 < layer_range * layer_range"):
            self.assertIn(text, capture)
        layers = level[level.index("static unsigned fairy_layers("):]
        layers = layers[:layers.index("\n}\n")]
        for text in ("shadow_foot_layer_weight(0.0f, 0.0f)", "f->lit", "n < SHADOW_FOOT_LIGHTS - 1"):
            self.assertIn(text, layers)
        self.assertNotIn("shadow_foot_layer_distinct", layers)   # her ruling 2026-10-27: overlapping cones are all drawn (no merge)
        draw = level[level.index("static void draw_shadows(void) {"):]
        draw = draw[:draw.index("\n}\n")]
        for text in ("fairy_layers(fig_f, L->shadow_dir, lay)", "shadow_foot_layer_range_fade(", "fairy_extra_quads < SHADOW_FOOT_LAYER_FRAME", "intensity * lay[li].w * ext * fade",
                     "shadow_cone_layers && (fig_f->extra || fig_f->lit)"):
            self.assertIn(text, draw)
        self.assertIn("int dynlight_reach(", (ROOT / "src/dynlight.h").read_text(encoding="utf-8"))

    def test_documented(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        for text in ("Within 30 m (half that range), up to 3 further lights add a fainter cone each under each foot", "up to 8 cones a character", "Fixed sun none (one cone a foot)"):
            self.assertIn(text, readme)
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        for text in ("EXTRA LAYERS", "fairy_layers", "dynlight_reach", "shadow_foot_layer_weight"):
            self.assertIn(text, controls)
        menu_draw = menu_draw_source()
        self.assertIn("Foot cones to 61 m, up to 8 a character.", menu_draw)   # FAIRY (the 30 m / 3 lights detail is in the guide since the menu-note rule of 2026-10-29)
        self.assertIn("Character torso and limbs receive soft self-shadowing that appear in cutscenes. All characters receive FAIRY shadows in addition.", menu_draw)   # ROCKFORT LOW
        self.assertEqual(menu_draw.count("up to 8 a character"), 1)   # FAIRY alone; LOW and HIGH say foot cones
        self.assertNotIn("2 cones a character", menu_draw)
        self.assertIn("video_shadow_layers", controls)

    def test_tiers(self):
        """Which value draws the extra light cones: FAIRY, both FOGGY HILL (LOW since her ruling 2026-10-26), CALIBUR, WORLD SERIES yes; ITALIAN, OFF no; a deprecated value as the
        value it loads as; the capture skips the lights when the value has no layers."""
        import re
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        row = [int(x) for x in re.search(r"video_shadow_layers\[VIDEO_SHADOW_COUNT\] = \{ ([0-9, ]+) \}", menu_c).group(1).split(",")]
        kept = [x.strip() for x in re.search(r"video_shadow_kept\[VIDEO_SHADOW_COUNT\] = \{ ([^}]+)\}", menu_c).group(1).split(",")]
        self.assertEqual(len(row), 17)
        idx = {name: int(re.search(r"#define VIDEO_SHADOW_" + name + r" ([0-9]+)", menu_h).group(1)) for name in ("CAST", "SOFT_LIGHT", "SOFT_FULL", "MAP", "WORLD_SERIES", "ITALIAN")}
        self.assertEqual(row[idx["CAST"]], 1)          # FAIRY
        self.assertEqual(row[idx["SOFT_FULL"]], 1)     # FOGGY HILL (HIGH)
        self.assertEqual(row[idx["SOFT_LIGHT"]], 1)    # FOGGY HILL (LOW): the 8 cones as HIGH (her ruling 2026-10-26)
        self.assertEqual(row, [0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1])   # every cone value (YOKOSUKA 15 too); the blobs and OFF none
        self.assertEqual(row[idx["MAP"]], 1)
        self.assertEqual(row[idx["WORLD_SERIES"]], 1)
        self.assertEqual(row[idx["ITALIAN"]], 0)
        self.assertEqual(row[0], 0)
        self.assertEqual(row[8], row[idx["SOFT_LIGHT"]])   # 16 + SOFT LIMBS loads as FOGGY HILL (LOW)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("shadow_cone_layers = video_shadow_layers[s];", level)
        self.assertIn("if (shadow_cone_layers && f->feet && lamps && lamp_count > 0 && dist2 < layer_range * layer_range) {", level)
        shadow_h = (ROOT / "src/shadow.h").read_text(encoding="utf-8")
        half = float(re.search(r"#define SHADOW_FOOT_LAYER_RANGE ([0-9.]+)f", shadow_h).group(1))
        full = float(re.search(r"#define SHADOW_FAIRY_RANGE ([0-9.]+)f", shadow_h).group(1))
        self.assertEqual(half, 0.5 * full)   # half the cone range
        self.assertIn('cones %u (extra %u of %u)', level)   # the VERBOSE FOGGY row
        self.assertIn('shadow_soft_actors ? "HIGH" : "LOW", shadow_cone_layers ? "  layers" : ""', level)   # LOW no longer reads HIGH when its layers are on


class CaliburTests(unittest.TestCase):
    """CALIBUR (user 2026-10-23): HEDGEHOG (HIGH)'s stored value as the mesh volume; the range, FAIRY beyond it, HEDGEHOG (LOW) / (MED) deprecated."""

    def test_tables_names_and_migration(self):
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        self.assertIn("#define VIDEO_SHADOW_CALIBUR_LOW VIDEO_SHADOW_VOLUME", menu_h)   # deprecated 2026-10-25, loads as CALIBUR (13)
        self.assertNotIn("#define VIDEO_SHADOW_CALIBUR 13", menu_h)   # removed 2026-11-27 with the layer: 13 is SH4DOW MAP
        self.assertIn("#define VIDEO_SHADOW_MENU 6", menu_h)
        self.assertIn("#define VIDEO_SHADOW_MAP 13   /* REMOVED 2026-12-02", menu_h)   # SH4DOW MAP (2026-11-27 .. 12-01): the stored value of CALIBUR; loads as ROCKFORT LOW
        self.assertRegex(menu, r"video_shadow_mesh\[VIDEO_SHADOW_COUNT\] = \{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 0, 1, 0, 0 \}")
        self.assertIn("VIDEO_SHADOW_FAIRY, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL_HIGH,\n", menu)
        self.assertRegex(menu, r"video_shadow_kept\[VIDEO_SHADOW_COUNT\] = \{ 0, VIDEO_SHADOW_ITALIAN, VIDEO_SHADOW_ITALIAN, 3, 4, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL,")
        self.assertRegex(menu, r"video_shadow_vehicles\[VIDEO_SHADOW_COUNT\] = \{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0 \}")   # WORLD SERIES keeps its vehicle volumes, SH4DOW MAP drops them
        draw = menu_draw_source()
        self.assertNotIn("HEDGEHOG", draw)   # no HEDGEHOG name left in the menu
        self.assertIn('"FAIRY", "", "", "",', draw)

    def test_the_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        hero = level[level.index("static int shadow_hero_of("):]
        hero = hero[:hero.index("\n}\n")]
        for text in ("shadow_actor_in_range(&a, cls, dist2, was)", "if (shadow_mesh_mode) {", "sv_range_cur[sv_range_cur_count++]"):
            self.assertIn(text, hero)
        volumes = level[level.index("static void draw_shadow_volumes(void) {"):]
        volumes = volumes[:volumes.index("\n}\n")]
        for text in ("target = sv_shadow_scale(L->shadow_color, intensity * fade);", "!drew || shadow_is_vehicle(q->placement) ? 0 : 1", "if (!h) continue;"):
            self.assertIn(text, volumes)
        self.assertIn("prim_mod_cmd = sv_hero && (!shadow_mesh_mode || WS_SELF_CAST) ? shadow_mod_cmd : 0;", level)
        self.assertIn("shadow_tint = shadow_mesh_mode == 2;", level)   # CALIBUR (3) has no two-volume receivers
        self.assertIn("#define FAIRY_CAPTURES (FAIRY_CASTERS + 4)", level)   # 4: WORLD SERIES' slots (WS_HEROES; CALIBUR's 8 went with the value, 2026-11-27)
        self.assertIn("fairy_count < FAIRY_CASTERS + WS_HEROES", level)
        draws = level[level.index("static void draw_shadows(void) {"):]
        draws = draws[:draws.index("\n}\n")]
        self.assertIn("shadow_fairy && q->volume != 2 && !box", draws)
        header = (ROOT / "src/shadow.h").read_text(encoding="utf-8")
        for text in ("#define SHADOW_VOLUME_RANGE 3.0f", "#define SHADOW_VOLUME_HYSTERESIS 1.2f"):
            self.assertIn(text, header)
        self.assertNotIn("SHADOW_CALIBUR_KEEP", header)   # CALIBUR's darkness went with CALIBUR (2026-11-27)
        self.assertNotIn("SHADOW MAP", (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8"))   # removed 2026-12-02 (her order); CONTROLS.md keeps the history
        self.assertIn("SHADOW MAP LOW and HIGH removed 2026-12-02", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))


class HeroRangeTests(unittest.TestCase):
    """Her confirmed order 2026-10-23: heroes first within 3 wu, vehicles within 5 wu of the hull, the other friendly characters last, no enemies, in three passes by priority."""

    def test_the_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        hero = level[level.index("static int shadow_hero_of("):]
        hero = hero[:hero.index("\n}\n")]
        for text in ("shadow_character_class(&a)", "shadow_actor_in_range(&a, cls, dist2, was)", "a.speaking = !pl->non_speaking", "a.lifepod_scene = cine_lifepod_scene", "a.hostile = m->shadow_hostile"):
            self.assertIn(text, hero)
        vehicle = level[level.index("static int shadow_vehicle_of("):]
        vehicle = vehicle[:vehicle.index("\n}\n")]
        self.assertIn("shadow_volume_in_range_class(SHADOW_CLASS_VEHICLE, hull * hull, was)", vehicle)
        capture = level[level.index("static int ws_capture("):]
        capture = capture[:capture.index("\n}\n")]
        for text in ("shadow_slot_pick(sp, sd, ws_hero_count, WS_HEROES, prio, dist2)", "ws_walk_t *w = &ws_tmp;", "sm_lit_copy(&h->mesh, &w->mesh);", "shadow_heroes[j].mesh = -1;"):
            self.assertIn(text, capture)
        volumes = level[level.index("static void draw_shadow_volumes(void) {"):]
        volumes = volumes[:volumes.index("\n}\n")]
        for text in ("for (unsigned pass = first_pass; ready && pass <= last_pass; pass++)", "if (pass && (!h || h->prio != pass)) continue;", "SHADOW_CLASS_HERO : 0"):
            self.assertIn(text, volumes)
        self.assertIn("cine_lifepod_scene=0;", level)
        self.assertIn("if(models[model].shadow_lifepod) cine_lifepod_scene=1;", level)
        self.assertIn("shadow_model_flags(m, name);", level)
        flags = level[level.index("static void shadow_model_flags("):]
        flags = flags[:flags.index("\n}\n")]
        for text in ("SHADOW_CREW_CREWMAN", "SHADOW_CREW_PILOT", "SHADOW_CREW_ENGINEER", "johnson", "elite", "grunt", "jackal", "hunter", "flood", "sentinel", "lifepod"):
            self.assertIn(text, flags)
        header = (ROOT / "src/shadow.h").read_text(encoding="utf-8")
        for text in ("#define SHADOW_VEHICLE_RANGE 5.0f", "#define SHADOW_VOLUME_RANGE 3.0f", "shadow_character_class(", "shadow_slot_pick("):
            self.assertIn(text, header)

    def test_notes_and_docs_say_heroes_3_wu_5_wu(self):
        draw = menu_draw_source()
        self.assertNotIn("Soft shadows under the nearest characters and vehicles.", draw)   # SH4DOW MAP's note went with it (2026-12-02)
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("within 15 m of its hull", readme)   # World Series keeps the 15 m vehicles
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        for text in ("shadow_character_class", "SHADOW_VEHICLE_RANGE", "shadow_slot_pick"):
            self.assertIn(text, controls)


class ChiefRulesTests(unittest.TestCase):
    """Her rule 6 (2026-10-23): the cutscene Chief always has his volume; the first person Chief a round blob (CALIBUR / WORLD SERIES); the Chief in a vehicle."""

    def test_the_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        hero = level[level.index("static int shadow_hero_of("):]
        hero = hero[:hero.index("\n}\n")]
        for text in ("a.cutscene = (cinema_mode || cinematic_on) ? 1 : 0; a.seated = pl->seated != 0;", "the Chief in a cutscene: always"):
            self.assertIn(text, hero)
        self.assertIn("(!pl->seated || (shadow_hero_seated && m->chief))", level)   # a rider Chief is queued on a value that keeps him
        self.assertIn("m->chief && shadow_mesh_mode && (cinema_mode || cinematic_on) && !pl->seated ? 0.0f : dist2", level)   # and the cutscene Chief is first in the queue
        draws = level[level.index("static void draw_shadows(void) {"):]
        draws = draws[:draws.index("\n}\n")]
        self.assertIn("placements[q->placement].seated) continue;", draws)   # a rider has no disc, only his volume
        self.assertIn("!placements[q->placement].blob_only", draws)   # the stand-in keeps out of the cone count
        blob = level[level.index("static void player_shadow_enqueue(void) {"):]
        blob = blob[:blob.index("\n}\n")]
        for text in ("gallery_on", "cinema_mode", "cinematic_on", "player_vehicle >= 0", "gameplay.player.dead", "player_body < 0", "COLL_EYE_CROUCH : COLL_EYE_STAND", "shadow_enqueue((uint32_t)(p - placements), 0.0f, 1000.0f)", "p->hidden = 1; p->blob_only = 1"):
            self.assertIn(text, blob)
        self.assertIn("player_shadow_enqueue();", level)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertRegex(menu, r"video_shadow_seated\[VIDEO_SHADOW_COUNT\] = \{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0 \}")   # SH4DOW MAP: a rider casts nothing
        for doc, text in (("docs/GAME_GUIDE.md", "first-person"), ("docs/CONTROLS.md", "player_shadow_enqueue"), ("docs/PERF_NOTES.md", "The Chief's shadow rules")):
            self.assertIn(text, (ROOT / doc).read_text(encoding="utf-8"), doc)


class CutsceneVehicleTests(unittest.TestCase):
    """Her boot 2026-10-23: no shadow under the x10 hangar's Warthogs. They are cinematic actors (level.c cinematic_models: kind = the actor's, vehicle slot 0), which shadow_caster
    never let in; every vehicle test in the shadow code now goes through shadow_is_vehicle_placement."""

    def test_the_vehicle_tests_know_the_cutscene_kind(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("return shadow_is_caster(m->distant, m->machine, pl->actor, pl->vehicle, pl->kind, pl->corpse, pl->seated, m->character || m->shadow_box);", level)   # #151 the x70 Longsword (scenery)
        self.assertIn("shadow_is_vehicle_placement(placements[placement].vehicle, placements[placement].kind)", level)
        self.assertIn("const int box = shadow_is_vehicle(q->placement);", level)
        self.assertIn("const int vehicle = shadow_is_vehicle_placement(pl->vehicle, pl->kind) || m->shadow_box || (gallery_on && gallery_vehicle);", level)
        self.assertIn("if (!h) continue;   /* round shadows only (user 2026-10-21)", level)   # a vehicle is on the hero list only for its WORLD SERIES mesh (shadow_vehicle_capture)
        self.assertIn("!shadow_is_vehicle_placement(pl->vehicle, pl->kind) || pl->seated", level)
        self.assertNotIn("placements[q->placement].vehicle", level)   # no raw slot test left in the shadow code
        self.assertIn("p->kind=(uint8_t)a->kind;", level)   # cinematic_models: the actor's kind is what marks the cutscene vehicle
        header = (ROOT / "src/shadow.h").read_text(encoding="utf-8")
        self.assertIn("#define SHADOW_KIND_VEHICLE 2", header)

    def test_the_box_stays_under_a_vehicle_volume(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("q->volume = !drew || shadow_is_vehicle(q->placement) ? 0 : 1;", level)   # the contact patch is drawn whatever the volume does
        for doc in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md"):
            self.assertIn("contact patch", (ROOT / doc).read_text(encoding="utf-8"), doc)


class VehicleVolumeTests(unittest.TestCase):
    """CALIBUR (HIGH) / WORLD SERIES (HIGH) / (COLOUR) (user 2026-10-23: "give vehicles shadows too ... a new Low/High"): a vehicle's far mesh as a volume, in range from its hull."""

    def test_the_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        vehicle = level[level.index("static int shadow_vehicle_of("):]
        vehicle = vehicle[:vehicle.index("\n}\n")]
        for text in ("shadow_vehicle_volumes", "pl->vehicle", "pl->seated", "m->radius * shz_fabsf(pl->scale)", "shadow_volume_in_range_class(SHADOW_CLASS_VEHICLE, hull * hull, was)"):
            self.assertIn(text, vehicle)
        self.assertIn("(!draw_ctx.skinned && !shadow_is_vehicle(placement))", level)   # an unposed vehicle still has its mesh
        self.assertIn("shadow_vehicle_volumes = video_shadow_vehicles[s];", level)
        models = level[level.index("static void draw_models("):]
        self.assertIn("shadow_vehicle_of(m, pl, placement_order[k].i, dist2, &sv_hull2) && shadow_vehicle_capture(placement_order[k].i)", models)
        self.assertIn("shadow_vehicle_volumes && gallery_vehicle && shadow_mod_cmd && shadow_volume_mode && shadow_vehicle_capture(0)", level)
        header = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        for text in ("#define VIDEO_SHADOW_COUNT 17", "#define VIDEO_SHADOW_YOKOSUKA 15", "#define VIDEO_SHADOW_WORLD_SERIES_HIGH 14", "#define VIDEO_SHADOW_WORLD_SERIES 12"):
            self.assertIn(text, header)
        for doc, text in (("docs/GAME_GUIDE.md", "vehicle"), ("docs/CONTROLS.md", "shadow_vehicle_of"), ("docs/PERF_NOTES.md", "Vehicle volumes")):
            self.assertIn(text, (ROOT / doc).read_text(encoding="utf-8"), doc)


class TwoVolumeTests(unittest.TestCase):
    """WORLD SERIES (HIGH) (user 2026-10-22): the receivers go out as PVR two-volume polygons, tinted inside Brooks' volumes; 64 B vertices cost two units."""

    def test_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        prim = level[level.index("static __attribute__((noinline)) const pvr_poly_hdr_t *world_header("):]
        prim = prim[:prim.index("\n}\n")]
        for text in ("PVR_TA_CMD_MODIFIERMODE", "f->mode2_1 = f->mode2;", "f->mode3_1 = f->mode3;", "*mod2 = (uint8_t)(two ? ((f->cmd & PVR_TA_CMD_TXRENABLE) ? 1 : 2) : 0);"):
            self.assertIn(text, prim)
        self.assertIn("pvr_prim((void *)s, sizeof(*s));\n    ta_mod2 = mod2;", level)   # prim_world: after the header, which level_prim's ta_mod2 = 0 would undo
        self.assertIn("#define pvr_prim(data, size) level_prim((data), (size))", level)
        self.assertIn("if ((*(const uint32_t *)data >> 29) != 7u) ta_mod2 = 0;", level)
        for fn in ("static inline __attribute__((always_inline)) void ta_vertex(", "static void emit(", "static inline void mstrip_send("):
            body = level[level.index(fn):]
            body = body[:body.index("\n}\n")]
            self.assertIn("ta_vertex_inside(", body, fn)
        self.assertIn("chunk_strips(c, idx, cull, reject, SM_BASE, 1)", level)
        send = level[level.index("static inline __attribute__((always_inline)) void strip_send("):]
        send = send[:send.index("\n}\n")]
        two = send[send.index("    if (m2) {"):send.index("    } else {")]   # F-WORLD-SQSEND: the 64 B two-volume vertex stays on KallistiOS's direct render
        self.assertLess(two.index("pvr_dr_commit(out);"), two.index("ta_vertex_inside(vu, vv, argb, oargb);"))   # its second half follows the first
        self.assertNotIn("ta_vertex_inside(", send[send.index("    } else {"):])   # the store-queue branch is the 32 B single-volume vertex only
        # an UNTEXTURED receiver (the viewer's floor) is the 32 B pvr_vertex_pcm_t (KOS: argb0, argb1 in words 4-5), never the 64 B textured pair
        self.assertIn("static inline __attribute__((always_inline)) void pcm_colours(pvr_vertex_t *d, uint32_t argb) {", level)
        for fn in ("static inline __attribute__((always_inline)) void ta_vertex(", "static void emit("):
            body = level[level.index(fn):]
            body = body[:body.index("\n}\n")]
            self.assertIn("if (ta_mod2 == 2) pcm_colours(", body, fn)
            self.assertIn("ta_mod2 == 1", body, fn)
        self.assertIn("t->vl -= m2 ? 2 : 1;", level)
        self.assertIn("pvr_set_shadow_scale(!shadow_tint, sv_scale);", level)
        self.assertIn("shadow_tint = shadow_mesh_mode == 2;", level)   # CALIBUR (3) has no two-volume receivers
        self.assertIn("m2 %lu", level)

    def test_readme_cost(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        row = next(line for line in readme.splitlines() if line.startswith("| Shadows | off,"))
        self.assertIn("Fairy (Performance), Rockfort low (Balanced), Rockfort high (Fidelity), World Series", row)   # 2026-12-02: SHADOW MAP removed, Rockfort is Balanced again
        self.assertIn("SH4DER-PVR Copyright (c) 2026 Jilted Valkyrie", row)   # the Rockfort credit (menu text pass 2026-10-24; the menu notes dropped it 2026-11-03, the credits hold it); no cost wording in the row


class ViewerShadowReview(unittest.TestCase):
    """The review of the viewer's shadow hooks (dc-halo-40, 940a821): FAIRY's feet in the bind pose and a vehicle entry's box."""

    def test_fairy_feet_without_a_skin(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = level[level.index("static void fairy_capture("):]
        body = body[:body.index("\n}\n")]
        self.assertNotIn("if (!draw_ctx.skinned || !m->node_c", body)   # no skin is no longer no feet
        self.assertIn("if (draw_ctx.skinned) {", body)
        self.assertIn("shz_fmaf(pl->scale, shz_vec3_dot(shz_vec3_init(r[a * 3], r[a * 3 + 1], r[a * 3 + 2]), shz_vec3_init(c[0], c[1], c[2])), pl->pos[a])", body)

    def test_vehicle_entry_keeps_its_box_and_never_a_volume(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("gallery_vehicle = e->tab == GALLERY_TAB_VEHICLES;", level)
        self.assertIn("(gallery_on && gallery_vehicle)", level)   # shadow_is_vehicle: the viewer's vehicle entry (draw_shadows' box and draw_shadow_volumes' skip go through it since 2026-10-23)
        self.assertIn("const int vehicle = shadow_is_vehicle_placement(pl->vehicle, pl->kind) || m->shadow_box || (gallery_on && gallery_vehicle);", level)


class VehicleQueueTests(unittest.TestCase):
    def test_vehicles_queue_beside_the_character_cap_and_draw_first(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("shadow_queue_add(shadow_queue, shadow_count, shadow_cap, SHADOW_VEHICLES, placement, dist2, diameter, shadow_is_vehicle(placement))", level)
        self.assertIn("static shadow_queue_t shadow_queue[SHADOW_QUEUE + SHADOW_VEHICLES];", level)
        draws = level[level.index("static void draw_shadows(void) {"):]
        draws = draws[:draws.index("\n}\n")]
        self.assertIn("for (uint32_t pass = 0; pass < 2; pass++)", draws)
        self.assertIn("if (box != (pass == 0)) continue;", draws)
        header = (ROOT / "src/shadow.h").read_text(encoding="utf-8")
        for text in ("#define SHADOW_VEHICLES 8", "shadow_queue_add("):
            self.assertIn(text, header)
        for doc in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md"):
            self.assertIn("ALWAYS", (ROOT / doc).read_text(encoding="utf-8"), doc)



class YokosukaTests(unittest.TestCase):
    """YOKOSUKA (her order 2026-11-03, stored 15, appended): every per-value table holds an explicit 16th entry (a short initialiser zero-fills: kept[15] 0 reads OFF,
    notes[15] NULL crashes; Parity's trap), no preset holds it, kept[15] is itself, and in play it lays CALIBUR's layer on the nearest 3."""

    def test_tables_have_sixteen(self):
        import re
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        tables = re.findall(r"(video_shadow_\w+)\[VIDEO_SHADOW_COUNT\] = \{([^}]*)\}", menu_c)
        self.assertGreaterEqual(len(tables), 12)   # 13 before video_shadow_play_cap went (2026-11-27)
        for name, body in tables:
            self.assertEqual(len([x for x in body.split(",") if x.strip()]), 17, name)
        order = re.search(r"video_shadow_order\[VIDEO_SHADOW_MENU\] = \{([^}]*)\}", menu_c).group(1)
        self.assertEqual([x.strip() for x in order.split(",")][3:5], ["VIDEO_SHADOW_FOGGY_HILL", "VIDEO_SHADOW_FOGGY_HILL_HIGH"])   # the ladder FAIRY < ROCKFORT (SHADOW MAP removed 2026-12-02)
        self.assertEqual([x.strip() for x in order.split(",")][-1], "VIDEO_SHADOW_WORLD_SERIES")   # YOKOSUKA retired 2026-11-27
        self.assertIn("#define VIDEO_SHADOW_MENU 6", (ROOT / "src/menu.h").read_text(encoding="utf-8"))
        self.assertNotIn("video_shadow_play_cap", menu_c)   # CALIBUR 6 / YOKOSUKA 3 went with the layer, the table with them (2026-11-27)
        self.assertRegex(menu_c, r"video_shadow_mesh\[VIDEO_SHADOW_COUNT\] = \{[^}]*, 0 \}")
        self.assertRegex(menu_c, r"video_shadow_soft_actors\[VIDEO_SHADOW_COUNT\] = \{[^}]*, 0 \}")
        draw = menu_draw_source()
        names = draw[draw.index("shadow_names[VIDEO_SHADOW_COUNT] = {"):]
        self.assertEqual(names[:names.index("};")].count('"'), 34)
        notes = draw[draw.index("notes[VIDEO_SHADOW_COUNT] = {"):]
        notes = notes[:notes.index("};")]
        self.assertEqual(len(re.findall(r'"[^"]*"', notes)), 17)
        gallery = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
        self.assertIn('gallery_shadow_names[GALLERY_SHADOWS] = { "OFF", "CHAO", "FAIRY", "ROCKFORT LOW", "ROCKFORT HIGH", "WORLD SERIES" };', gallery)
        self.assertIn("{ VROW_OBJECT_SHADOWS, 17,", (ROOT / "src/video_costs.c").read_text(encoding="utf-8"))

    def test_docs(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        for text in ("**Chao** (after Sonic Adventure's round blob under every character)", "**Fairy** (a wink at Ocarina of Time's fairy light at your feet; the cone itself is ours;",
                     "after World Series Baseball 2K2's blue-grey shadow on the field. Used with permission by John Brooks.",
                     "World Series applies on the next level load."):
            self.assertIn(text, readme)
        self.assertIn("YOKOSUKA 15 retired, loads as 13", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))

if __name__ == "__main__":
    unittest.main()


class HeroOverrideWiringTests(unittest.TestCase):
    """The map editor's Hero shadow (profile hero -> cinematics.bin OP_HERO 36 -> actor->shadow_hero -> placement_t.shadow_hero -> shadow_actor_t.override)."""

    def test_wiring(self):
        cine = (ROOT / "src/cinematic.c").read_text(encoding="utf-8")
        self.assertIn("OP_HERO = 36,", cine)
        self.assertIn("e->op != OP_HERO", cine)
        self.assertIn("if (e->op == OP_HERO && (e->arg >= 65536 || e->aux < 1 || e->aux > 2)) return 0;", cine)
        self.assertIn("actor->shadow_hero = (uint8_t)e->aux;", cine)
        self.assertIn("actor->hidden = 0; actor->shadow_hero = 0;", cine)   # CREATE resets it to the rules
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("p->shadow_hero=a->shadow_hero;", level)
        self.assertIn("a.override = pl->shadow_hero;", level)
        builder = (ROOT / "tools/assets/build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("HERO = 36", builder)
        self.assertIn("self.emit(HERO, index, force)", builder)
        self.assertIn("OP_HERO = 36", (ROOT / "tools/mapeditor/formats.py").read_text(encoding="utf-8"))
        self.assertEqual(36, int(next(line for line in builder.splitlines() if line.startswith("HERO = ")).split("=")[1].split()[0]))

    def test_docs(self):
        for name in ("docs/archive/build/CUTSCENE_EDITOR.md", "docs/archive/build/DCE_MAP_EDITOR.md", "docs/PERF_NOTES.md", "docs/CONTROLS.md"):
            self.assertIn("Hero shadow", (ROOT / name).read_text(encoding="utf-8"), name)


class DeadLimbPrismTests(unittest.TestCase):
    """2026-11-27 (Lead): the limb-prism volumes (4 / 8 VOLUME) and the 16 VOLUME caster prism are unreachable, so their code and their node spheres are gone."""

    def test_no_reachable_value_has_a_volume_without_a_mesh(self):
        import re
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        raw = {m.group(1): m.group(2) for m in re.finditer(r"#define (VIDEO_SHADOW_\w+) (\w+)", menu_h)}
        names = {}
        for key in raw:   # an alias (FOGGY_HILL = SOFT_LIGHT) follows its target
            val = raw[key]
            while val in raw:
                val = raw[val]
            if val.isdigit():
                names[key] = int(val)

        def table(name):
            body = re.search(r"video_shadow_" + name + r"\[VIDEO_SHADOW_COUNT\] = \{([^}]*)\}", menu_c).group(1)
            return [names.get(x.strip(), None) if not x.strip().isdigit() else int(x) for x in body.split(",") if x.strip()]

        kept, volume, mesh = table("kept"), table("volume"), table("mesh")
        self.assertEqual(len(kept), 17)
        for stored in range(17):
            value = kept[stored]
            self.assertEqual(kept[value], value, stored)   # menu_sanitize leaves only a fixed point of video_shadow_kept (menu.c:855)
            if volume[value]:
                self.assertTrue(mesh[value], f"stored {stored} -> {value}: a volume with no mesh is the limb prism path")
        for old in (5, 6, 7):
            self.assertEqual(kept[old], names["VIDEO_SHADOW_FOGGY_HILL"], old)
        for old in (13, 15, 16):   # SHADOW MAP LOW / HIGH removed 2026-12-02, YOKOSUKA retired: ROCKFORT LOW
            self.assertEqual(kept[old], names["VIDEO_SHADOW_FOGGY_HILL"], old)

    def test_one_definition_of_shadow_setting(self):
        import re
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertEqual(len(re.findall(r"^static int shadow_setting\b", level, re.M)), 1)   # a second one (the pre-vehicles line) is a leftover of a stacked patch
        self.assertEqual(len(re.findall(r"^static int shadow_applied\b", level, re.M)), 1)

    def test_the_code_is_gone(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        for text in ("sv_limb(", "sv_caster(", "sv_clip_near(", "sv_send(", "sv_prism(", "h->down", "straight_down", "float c[SV_HERO_NODES][3]"):
            self.assertNotIn(text, level)
        self.assertIn("typedef struct { uint16_t placement; uint8_t prio; int8_t mesh; } shadow_hero_t;", level)
