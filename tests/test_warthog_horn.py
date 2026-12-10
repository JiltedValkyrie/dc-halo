r"""The Warthog horn (Halo: DCE DEPARTURE, no CE source; Halo 2 lsnd sound\vehicles\warthog\warthog_horn, docs/archive/audio/AUDIO.md "Vehicle sound: the horn").

Source pins for the glue that the host tests cannot reach: the driver's seat gate in src/level.c (vehicle_seated_input, after the passenger and gunner
return), the frame hook (vehicle_sound_frame calls vehsound_horn before vehsound_update), the ZOOM / FIRE mapping (src/controls.c controls_vehicle_map),
the runtime (src/vehsound.c vehsound_horn: the "in" once, the loop after HORN_IN_TICKS, no gameplay or dialogue call), the bake (vehicle_audio.py horn
blocks), and the docs that name the horn. The numbers are host tested: tests/controls_test.c (test_vehicle_horn), tests/vehsound_test.c (test_horn),
tests/test_vehicle_audio.py (HornBakeTests, the fixture blocks). Run: python -m unittest tests.test_warthog_horn
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def body(text, name):
    """The text of the C function `name` (from its header line to the next line that starts at column 0 with a closing brace)."""
    m = re.search(r"^(?:static )?[\w \*]+\b" + re.escape(name) + r"\([^)]*\) \{\n", text, re.M)
    assert m, name
    end = text.index("\n}\n", m.end())
    return text[m.start():end]


class LevelHookTests(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")

    def test_the_driver_gate_is_the_shared_helper_with_the_seat_state_passed_in(self):
        gate = [ln for ln in self.level.splitlines() if "vehicle_horn_want = cv.horn" in ln]
        self.assertEqual(len(gate), 1, gate)
        line = gate[0]
        self.assertIn("vehicle_horn_gate(vehicle_defs.types[v->type].vehicle_type, v->seat_phase, 1, entered_now, gameplay.player.dead, cinema_mode)", line)
        self.assertIn("cv.horn &&", line)

    def test_the_helper_is_the_one_rule_in_the_header(self):
        h = read("src/vehsound.h")
        self.assertIn("static inline int vehicle_horn_gate(int vehicle_type, int seat_phase, int driver, int entered_now, int dead, int cinema) {", h)
        self.assertIn("return vehicle_type == DCVH_VEHICLE_HUMAN_JEEP && seat_phase == VEHICLE_PHASE_SEATED && driver && !entered_now && !dead && !cinema;", h)

    def test_the_gate_sits_after_the_passenger_and_gunner_return(self):
        fn = body(self.level, "vehicle_seated_input")
        passenger_return = fn.index("        return;\n    }\n    vehicle_control_t *c = &vehicle_ctl[player_vehicle];")
        gate = fn.index("vehicle_horn_want = ")
        self.assertLess(passenger_return, gate)

    def test_the_driver_zoom_is_no_script_zoom_and_the_rest_is_unchanged(self):
        lines =[ln for ln in self.level.splitlines() if "bits|=CAMP_ACT_ZOOM" in ln]
        self.assertEqual(len(lines), 1, lines)
        self.assertIn("!horn_press", lines[0])
        self.assertIn("((raw.pressed>>ACT_ZOOM)&1)", lines[0])
        press = [ln for ln in self.level.splitlines() if "const int horn_press=" in ln]
        self.assertEqual(len(press), 1, press)
        self.assertIn("vehicle_horn_driver_seated()", press[0])
        self.assertIn("!((raw.held>>ACT_FIRE)&1)", press[0])
        helper = body(self.level, "vehicle_horn_driver_seated")
        self.assertIn("vehicle_horn_gate(", helper)
        self.assertIn("v->driver == 0", helper)

    def test_the_frame_hands_the_hold_to_vehsound_before_the_update_and_clears_it(self):
        fn = body(self.level, "vehicle_sound_frame")
        early = fn.index("vehicle_horn_want = 0; vehicle_sound_events_clear(); return;")
        gate = fn.index("!vehsound_actor_count()")
        self.assertLess(early, fn.index("return;"))
        self.assertLess(gate, early)   # the sentinel gate stays first (tests/test_sentinel_hum.py)
        hook = fn.index("vehsound_horn(vehicle_horn_want, vehicle_horn_at);")
        clear = fn.index("vehicle_horn_want = 0;", hook)
        update = fn.index("vehsound_update(dt, &view, src, count);")
        self.assertLess(hook, clear)
        self.assertLess(clear, update)

    def test_the_horn_position_is_the_vehicle_bounding_centre(self):
        fn = body(self.level, "vehicle_seated_input")
        self.assertIn("vehicle_bounding_centre(&vehicle_defs, v, vehicle_horn_at);", fn)

    def test_the_static_flags_exist(self):
        self.assertIn("static int vehicle_horn_want;", self.level)
        self.assertIn("static float vehicle_horn_at[3];", self.level)


class ControlsTests(unittest.TestCase):
    def test_zoom_is_the_horn_and_fire_cancels_it(self):
        c = read("src/controls.c")
        line = [ln for ln in c.splitlines() if "out->horn = " in ln]
        self.assertEqual(len(line), 1)
        self.assertIn("ACT_ZOOM", line[0])
        self.assertIn("!((co->held >> ACT_FIRE) & 1u)", line[0])

    def test_the_header_has_the_field(self):
        self.assertIn("int horn;", read("src/controls.h"))


class RuntimeTests(unittest.TestCase):
    def setUp(self):
        self.vs = read("src/vehsound.c")
        self.horn = body(self.vs, "vehsound_horn")

    def horn_update(self):
        """The horn block of vehsound_update (from its comment to the state sweep)."""
        start = self.vs.index("/* Halo: DCE DEPARTURE horn (vehsound_horn): the press")
        return self.vs[start:self.vs.index("for (int i = 0; i < MAX_STATES; i++)                // a vehicle", start)]

    def test_the_press_plays_in_once_and_the_loop_waits_for_the_in_clip(self):
        self.assertIn("sfx_play(HORN_IN_TAG, to_volume(gh * vs_duck * vs_mute), ph);", self.horn_update())
        self.assertIn("if (vs_horn_ticks == 0)", self.horn_update())
        self.assertIn("vs_horn_ticks >= HORN_IN_TICKS", self.horn_update())
        self.assertIn("c->entry = vs_horn_loop;", self.vs)
        self.assertIn("#define HORN_IN_TAG 0x4F570000u", self.vs)   # the bake's HORN_TAG_BASE + 0 (tools/assets/vehicle_audio.py)

    def test_the_count_runs_only_while_audible(self):
        block = self.horn_update()
        self.assertIn("if (gh > 0.0f) {", block)
        self.assertIn("vs_horn_ticks += steps;", block)
        self.assertLess(block.index("if (gh > 0.0f) {"), block.index("vs_horn_ticks += steps;"))

    def test_pause_stops_the_horn_loop_voice_not_only_mutes_it(self):
        pause = body(self.vs, "vehsound_set_paused")
        self.assertIn("vs_voices[i].serial == HORN_SERIAL) vs_voice_release(&vs_voices[i]);", pause)
        self.assertLess(pause.index("vs_voice_release"), pause.index("sfx_loop_set(vs_voices[i].chan, 0, 128)"))

    def test_the_horn_is_a_vehicle_voice_candidate_with_the_higher_tier(self):
        self.assertIn("#define HORN_TIER 5", self.vs)
        self.assertIn("c->tier = HORN_TIER;", self.vs)
        self.assertIn("#define HORN_SERIAL 0x20000001u", self.vs)

    def test_the_horn_makes_no_gameplay_or_dialogue_call(self):
        for word in ("gameplay", "dialogue", "aivox", "ai_", "sound_event", "event_post", "sfx_play(", "sfx_loop_start("):
            self.assertNotIn(word, self.horn, word)

    def test_the_horn_is_loaded_for_the_campaign_only(self):
        self.assertIn("if (!MASKED && !vs_no_vehicles && sfx_block_find(HORN_IN_BLOCK, &hi) >= 0", self.vs)   # #45: and only on a BSP with a vehicle

    def test_the_vehsound_header_declares_the_api(self):
        h = read("src/vehsound.h")
        self.assertIn("void vehsound_horn(int want, const float pos[3]);", h)
        self.assertIn("int vehsound_horn_loaded(void);", h)


class BakeTests(unittest.TestCase):
    def test_the_bake_writes_two_blocks_and_the_loop_flag_follows_the_block(self):
        va = read("tools/assets/vehicle_audio.py")
        self.assertIn('HORN_LOOP_BLOCK, HORN_IN_BLOCK = "vehh0", "vehh1"', va)
        self.assertIn("loop=bname == HORN_LOOP_BLOCK", va)
        self.assertIn("blocks_json.append(dict(name=bname, bsps=[], entries=[entry]))", va)

    def test_the_bake_degrades_with_one_line_and_no_horn(self):
        va = read("tools/assets/vehicle_audio.py")
        self.assertIn("if horn_audio:", va)
        self.assertIn("the game runs with no horn", va)


class DocTests(unittest.TestCase):
    def test_controls_names_the_horn_on_z_and_the_rt_exception(self):
        c = read("docs/CONTROLS.md")
        row = [ln for ln in c.splitlines() if ln.startswith("| Zoom (LT, Z or middle mouse button)")]
        self.assertEqual(len(row), 1)
        self.assertIn("horn", row[0])
        self.assertIn("RT", row[0])
        self.assertNotIn("zoom, swap weapon", c)

    def test_vehicles_and_audio_name_the_horn(self):
        if not ((ROOT / "docs/archive/feature/VEHICLES.md").exists() and (ROOT / "docs/archive/audio/AUDIO.md").exists()):
            self.skipTest("docs/archive is git-ignored")
        self.assertIn("* **Horn (Halo: DCE DEPARTURE, no CE source).**", read("docs/archive/feature/VEHICLES.md"))
        audio = read("docs/archive/audio/AUDIO.md")
        self.assertIn("### Vehicle sound: the horn (Halo: DCE DEPARTURE, no CE source)", audio)
        self.assertIn("horn_loop", audio)


if __name__ == "__main__":
    unittest.main()
