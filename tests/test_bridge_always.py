"""a30 torpedo bridge machine drawn out to the far clip (her ruling 2026-10-30), src/level.c: model_t.bridge_always, object_reach_rule.

level.c cannot be built on the host, so these are source rules (as test_vehcoll LevelGlueTests); the SH-4 check is `sh-elf-gcc -fsyntax-only` of src/level.c with the Makefile's KOS flags.
* the flag is set only for a machine (kind 5) whose tag path holds torpedo_bridge\torpedo_bridge, in the same block as the door flags;
* object_reach_rule returns the bridge's reach (far clip, at least 50 wu) BEFORE the cinema_mode / distant early return, so a baked scene gets it too;
* the draw loop (draw_models) never distance-culls in cinema_mode, so the bridge is not dropped by range there; in gameplay the reach is the cull distance (placement_reach).
"""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def function(name):
    start = LEVEL.index(f"static float {name}(")
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class BridgeAlwaysTests(unittest.TestCase):
    def test_flag_is_set_for_the_torpedo_bridge_machine_only(self):
        self.assertIn("uint8_t bridge_always;", LEVEL)
        block = re.search(r"if \(p->kind == 5\) \{   /\* door_open_hidden.*?\n        \}", LEVEL, re.S).group(0)
        self.assertIn('models[p->model].bridge_always = dn && strstr(dn, "torpedo_bridge' + chr(92)*2 + 'torpedo_bridge") != NULL;', block)

    def test_reach_rule_answers_before_the_cinema_return(self):
        body = function("object_reach_rule")
        bridge = body.index("m->bridge_always && pl->kind == 5")
        self.assertLess(bridge, body.index("if (cinema_mode || m->distant) return 0.0f;"))
        self.assertIn("shz_fmaxf(far_gameplay, 50.0f)", body)
        self.assertLess(body.index("*fades = 0;"), bridge)   # no fade: it never ramps out

    def test_a_baked_scene_binds_the_bridge_to_its_device(self):
        """F122, widened by #143 (Parity A-wide 2026-11-08): the scene's load binds every machine row to its named valid device, so cinema_devices poses it (the a30 bridge,
        c10 x50 control_door_a); a device the gameplay load left unbound (its row in another BSP: control_door_a is in c10_interiorb only, the gameplay load before x50 is
        exteriora) is bound to this row (frame + bound flag, never the position: devices.c devices_bind); one bound by the gameplay load keeps its frame; a10 too since #268 (docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)."""
        at = LEVEL.index("if(campaign_mode && cinema_mode) {")
        block = LEVEL[at:LEVEL.index("if(campaign_mode && !cinema_mode) {", at)]
        self.assertNotIn("bridge_always", block)
        self.assertIn("if(p->kind!=5 || p->script_name<0 || p->script_name>=DEVICE_NAMES || !devices.dev[p->script_name].valid) continue;", block)
        self.assertIn("if(!devices.dev[p->script_name].bound) { devices_bind(&devices,(unsigned)p->script_name,p->pos,p->r);fresh++; }", block)
        self.assertIn('printf("CINE DEVICES: %u machine rows bound to their devices (%u bound by this scene load)\\n",bound,fresh);', block)
        self.assertIn("p->device=p->script_name;bound++;", block)
        self.assertEqual(block.count("devices_bind("), 1)   # only an unbound device: the gameplay frame of a bound one is kept
        dev = (Path(__file__).resolve().parents[1] / "src" / "devices.c").read_text(encoding="utf-8")
        bind = dev[dev.index("int devices_bind("):dev.index("int devices_frame(")]
        self.assertNotIn("position", bind)   # the bind never moves the device
        self.assertIn("int posed_device = (!cinema_mode || cinema_devices) && device_posed(m, pl);", LEVEL)

    def test_a_scene_machine_actor_takes_its_device(self):
        """#143 B: a scene's created machine (object_create_anew control_door_a) is posed from the device of its object name: only with cinema_devices (a10 too since her 2026-11-10 lift), only a valid bound one."""
        at = LEVEL.index("static int cinematic_models(const cinematic_frame_t *frame) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        line = "if(p->kind==5 && cinema_devices && a->object_index<DEVICE_NAMES && devices.dev[a->object_index].valid && devices.dev[a->object_index].bound) p->device=(int16_t)a->object_index;"
        self.assertIn(line, body)
        self.assertLess(body.index("p->device=p->actor=-1;"), body.index(line))
        self.assertIn("cinema_devices=devices.count>0;", LEVEL)   # a10 too since her 2026-11-10 lift (docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)

    def test_c10_control_door_a_is_an_interiorb_machine_row(self):
        """#143 bake read: control_door_a (object name 267) is a machine row of c10_interiorb alone, so after the exteriora gameplay load before x50 it is unbound until
        the interiorb scene load binds it (A), and that load's CINE DEVICES row counts it."""
        import json
        p = Path(__file__).resolve().parents[1] / "assets_build" / "c10" / "placements.json"
        if not p.exists():
            self.skipTest("c10 not built")
        rows = [r for r in json.loads(p.read_text(encoding="utf-8")) if r.get("name_index") == 267]
        self.assertEqual([(r["kind_id"], r["name"], r["bsps"]) for r in rows], [(5, "control_door_a", ["c10_interiorb"])])

    def test_a_scene_binds_its_gears(self):
        """#106: a scene's named gear machines (c40 / b40 holo ring, solar system) bind to their device after the BSP load and turn the machines on (cinema_devices), a level-start scene too; a10 too since her 2026-11-10 lift (docs/EXECUTIVEACTIONS.md)."""
        at = LEVEL.index("#106: the scene BSP's named gears spin")
        block = LEVEL[LEVEL.rindex("if(campaign_mode)", 0, at):LEVEL.index("loading_show(\"Preparing cutscene actors\"", at)]
        self.assertGreater(at, LEVEL.index("if(load_assets_chief2(bsp_name)<0) {"))
        self.assertIn("devices.dev[p->script_name].type!=2", block)
        self.assertIn("devices_bind(&devices,(unsigned)p->script_name,p->pos,p->r);", block)
        self.assertIn("cinema_devices=1;", block)
        # #269: a machine the scene load already bound (#143) still turns the machines on: a cold-start scene (theatre, c40 insertion) has devices.count 0
        self.assertNotIn("p->device>=0 ||", block)
        self.assertIn("if(p->device<0) { p->device=p->script_name;devices_bind(&devices,(unsigned)p->script_name,p->pos,p->r); }", block)
        self.assertGreater(block.index("cinema_devices=1;"), block.index("devices_bind(&devices,(unsigned)p->script_name,p->pos,p->r); }"))   # outside the bind
        self.assertIn("cinema_devices=devices.count>0;", LEVEL)   # F122: a run's scene (boxes from the gameplay load) unchanged
        refresh = LEVEL[LEVEL.index("static void devices_refresh_poses(int all) {"):LEVEL.index("static void lift_contact(")]
        self.assertLess(refresh.index("if(!boxed) continue;"), refresh.index("pose_device(dm,dev,skin);"))   # no collision box: no pose a tick

    def test_cinema_mode_never_distance_culls(self):
        self.assertIn("if (!cinema_mode && !m->distant && !shooter && dist2 > reach * reach) {", LEVEL)
        self.assertIn("float reach = placement_reach(m, pl, translucent);", LEVEL)


class BlueDeckTests(unittest.TestCase):
    """F122 (her order 2026-11-01): the a30 energy deck is drawn blue and see-through, with no animated energy shader. Why it was invisible (b15 BRIDGE DECK rows: texture resident, not culled, no lod, list room):
    the deck is a 16 vertex arch whose normals point up, facing_fade_vertices scaled it by |N.V| (fade mode none in its shader), and the game's HUE 150 tint left a dim green. All three fixes are the torpedo bridge's row only."""

    def test_the_blue_tint_replaces_the_unlit_level_for_the_bridge_alone(self):
        self.assertIn("static const float bridge_blue_tint[3] = { 0.30f, 0.75f, 1.00f };", LEVEL)
        self.assertIn("draw_tint = kind == 2 ? (m->energy_deck ? bridge_blue_tint : shader < 32 && (m->add_glow >> shader & 1u) ? (m == gen_glow_m ? gen_glow_tint : add_glow_white) : shader < 32 && (m->meter_mask >> shader & 1u) ? meter_tint : actor_tint_of(m, (unsigned)shader)) : NULL;", LEVEL)
        # draw_part reads draw_tint before the unlit screen level, so the deck never takes SCREEN_GLOW
        self.assertLess(LEVEL.index("else if (draw_tint) {"), LEVEL.index("else if (draw_unlit) fr = fg = fb = brightness * (draw_holo_screen"))

    def test_no_facing_fade_and_no_hue_tint_on_the_deck(self):
        self.assertIn("draw_kind == 2 && !m->energy_deck && !(cinema_mode && map_current() == MAP_A10)) facing_fade_vertices(", LEVEL)
        self.assertIn("if (h[GH_B_TINT] > 0.0f && !m->energy_deck) {", LEVEL)
        # the fade by position (0 until the span is half out) is still the deck's gain: the energy appears as the bridge extends
        self.assertIn("t->gain *= 1.0f - h[GH_B_AMOUNT] * 0.5f * (1.0f - shz_cosf(6.2831853f * (turns + h[GH_B_PHASE])));", LEVEL)

    def test_the_blue_is_blue(self):
        # the deck's texture mean (measured on the a30 bridge energy field map across the arch's whole uv tile) x the tint x the pulse's lowest full power gain
        tex = (29.9 / 255.0, 40.7 / 255.0, 86.1 / 255.0)
        tint = tuple(float(x) for x in re.search(r"bridge_blue_tint\[3\] = \{ ([\d.]+)f, ([\d.]+)f, ([\d.]+)f \}", LEVEL).groups())
        gain = 2.30 * 0.65   # ENERGY x the pulse's lowest point (AMOUNT 0.35)
        rgb = [t * c * gain for t, c in zip(tex, tint)]
        self.assertGreater(rgb[2], 0.4)                    # a clear blue
        self.assertGreater(rgb[2], 2.5 * rgb[1])           # blue over green
        self.assertGreater(rgb[1], 2.0 * rgb[0])           # and green over red: not white, not teal
        self.assertLess(rgb[2], 1.0)                       # the mean does not clip (the bright texels do, as an energy field)

    def test_the_arch_is_why_it_vanished(self):
        """The data: 16 vertices bound to the root node, normals up, so |N.V| from a player standing under it is small (the a30 map data, when built)."""
        import json
        import struct
        base = Path(__file__).resolve().parents[1] / "assets_build" / "a30"
        if not (base / "models.pak").is_file():
            self.skipTest("a30 not built")
        tag = next(e["tag"] for e in json.loads((base / "models.json").read_text(encoding="utf-8")) if e["name"].endswith("torpedo_bridge" + chr(92) + "torpedo_bridge"))
        pak = (base / "models.pak").read_bytes()
        blob = None
        for i in range(struct.unpack_from("<I", pak, 4)[0]):
            t, off, size = struct.unpack_from("<III", pak, 8 + 12 * i)
            if t == tag:
                blob = pak[off:off + size]
        offs = struct.unpack_from("<9I", blob, 36)
        shader, _, first_v, count, _, _ = struct.unpack_from("<hHIIII", blob, offs[6] + 40 * 2)
        self.assertEqual((shader, count), (2, 16))
        eye = (0.0, 0.0, 0.62)   # standing on the span, eye height
        cosines = []
        for j in range(count):
            b = offs[7] + (first_v + j) * 24
            x, y, z = struct.unpack_from("<3f", blob, b)
            nx, ny, nz = struct.unpack_from("<3b", blob, b + 12)
            vx, vy, vz = x - eye[0], y - eye[1], z - eye[2]
            dot = abs(nx * vx + ny * vy + nz * vz)
            cosines.append(dot / ((nx * nx + ny * ny + nz * nz) ** 0.5 * (vx * vx + vy * vy + vz * vz) ** 0.5))
        self.assertLess(sum(cosines) / len(cosines), 0.35)   # most of the arch faded to a third or less


if __name__ == "__main__":
    unittest.main()
