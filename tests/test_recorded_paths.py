"""Recorded unit controls (cutscene/recorded_animation_playback.c) decoded, and the biped's root motion under them."""
import math
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import recorded_paths as rp  # noqa: E402


def stream(events, facing_yaw=0.0):
    """A version 4 stream (unit control data version 4): the initial control, the three direction controllers, the events."""
    head = struct.pack("<BBHHH", 3, 0, 0, 0xffff, 0) + struct.pack("<2f", 0.0, 0.0)
    for _ in range(3):
        head += struct.pack("<3f", math.cos(facing_yaw), math.sin(facing_yaw), 0.0)
    head += struct.pack("<I2H", 0, 0, 0xffff)                 # the fields of control data versions 1 to 3
    controllers = struct.pack("<6h", *(int(round(facing_yaw / rp.ANGLE)), 0) * 3)
    return head + controllers + b"".join(events)


def event(kind, delta, data=b""):
    if delta == 0: header = bytes([kind << 2 | 0])
    elif delta == 1: header = bytes([kind << 2 | 1])
    elif delta < 256: header = bytes([kind << 2 | 2, delta])
    else: header = bytes([kind << 2 | 3]) + struct.pack("<H", delta)
    return header + data


class DecodeTests(unittest.TestCase):
    def test_throttle_and_facing_events_apply_when_due(self):
        s = stream([event(6, 3, struct.pack("<2f", 1.0, 0.0)),                  # tick 3: throttle forward
                    event(7 + 1, 5, struct.pack("<2b", 10, 0)),                 # 5 ticks later: facing yaw +10 units
                    event(1, 4)])                                               # the end, 4 ticks after that
        controls, finished = rp.decode(s, 4, 13)
        self.assertEqual(len(controls), 13)
        self.assertEqual([c.throttle[0] for c in controls[:5]], [0.0, 0.0, 0.0, 1.0, 1.0])
        self.assertAlmostEqual(math.atan2(controls[7].facing[1], controls[7].facing[0]), 0.0, places=6)
        self.assertAlmostEqual(math.atan2(controls[8].facing[1], controls[8].facing[0]), 10 * rp.ANGLE, places=6)
        self.assertEqual(finished, 12)

    def test_aiming_copies_facing_when_both_move(self):
        s = stream([event(7 + 3, 0, struct.pack("<2b", 20, 5)), event(1, 1)])
        controls, _ = rp.decode(s, 4, 2)
        self.assertEqual(controls[0].aiming, controls[0].facing)
        self.assertNotAlmostEqual(controls[0].facing[2], 0.0)

    def test_damaged_stream_is_refused(self):
        with self.assertRaises(ValueError): rp.decode(stream([event(6, 1, b"\x00")]), 4, 5)         # truncated throttle
        with self.assertRaises(ValueError): rp.decode(stream([event(30, 0)]), 4, 5)                # an event the table lacks
        with self.assertRaises(ValueError): rp.decode(b"\0" * 20, 4, 5)

    def test_every_a10_recording_ends_with_its_declared_length(self):
        assets = ROOT / "assets_build/a10"
        if not (assets / "tags.pak").exists(): self.skipTest("converted assets unavailable")
        from inspect_campaign import load_scenario
        scenario, _, _ = load_scenario(assets)
        rows = scenario["recorded animations"]
        self.assertEqual(len(rows), 99)
        for row in rows:
            controls, finished = rp.decode(row["recorded animation event stream"].bytes(), row["unit control data version"], row["length of animation"])
            self.assertEqual((len(controls), finished), (row["length of animation"], row["length of animation"] - 1), row["name"])


class SimulationTests(unittest.TestCase):
    clips = {
        "alert pistol idle": rp.Clip("alert pistol idle", 10, 0, [(0.0, 0.0, 0.0)] * 10),
        "alert pistol move-front": rp.Clip("alert pistol move-front", 4, 0, [(0.02, 0.0, 0.0)] * 4),
        "alert pistol turn-left": rp.Clip("alert pistol turn-left", 3, 0, [(0.0, 0.0, 0.5)] * 3),
        "alert pistol turn-right": rp.Clip("alert pistol turn-right", 3, 0, [(0.0, 0.0, -0.5)] * 3),
        "stand pistol idle": rp.Clip("stand pistol idle", 10, 0, [(0.0, 0.0, 0.0)] * 10),
    }

    @staticmethod
    def controls(count, throttle=(0.0, 0.0), yaw=0.0, flags=rp.CONTROL_FORCE_ALERT):
        out = []
        for _ in range(count):
            c = rp.Controls()
            c.state, c.aiming_speed, c.flags, c.weapon = 3, 0, flags, 0
            c.throttle, c.facing = throttle, (math.cos(yaw), math.sin(yaw), 0.0)
            c.aiming = c.looking = c.facing
            out.append(c)
        return out

    def run_sim(self, controls, yaw=0.0):
        return rp.simulate_biped(controls, 0.0, 0.0, yaw, self.clips, "pistol", 5.2359877, 0.0)

    def test_walking_moves_by_the_clip_root_motion_one_tick_after_the_throttle(self):
        path = self.run_sim(self.controls(10, throttle=(1.0, 0.0)))
        self.assertEqual(path[0][3], "alert pistol idle")      # the state only changes at the end of the tick the throttle arrives
        self.assertAlmostEqual(path[1][0], 0.0)
        self.assertEqual(path[1][3], "alert pistol move-front")
        self.assertAlmostEqual(path[9][0], 0.02 * 8, places=6)  # moved on ticks 2 to 9
        self.assertEqual([p[4] for p in path[1:7]], [0, 1, 2, 3, 0, 1])   # the loop wraps to the loop frame

    def test_the_body_follows_the_facing_at_the_turning_speed_while_moving(self):
        path = self.run_sim(self.controls(30, throttle=(1.0, 0.0), yaw=math.pi / 2))
        # 300 degrees a second = 0.1745 rad a tick: 90 degrees in 9 ticks of movement, then it holds
        yaws = [p[2] for p in path]
        self.assertAlmostEqual(yaws[0], 0.0)                      # standing on the first tick: the move state starts after it
        self.assertAlmostEqual(yaws[1], 5.2359877 / 30, places=5)
        self.assertAlmostEqual(yaws[3] - yaws[2], 5.2359877 / 30, places=5)
        self.assertAlmostEqual(yaws[-1], math.pi / 2, places=5)
        self.assertGreater(path[-1][1], 0.1)                     # and the path bends toward +y

    def test_standing_turns_only_past_the_threshold_with_the_turn_clip(self):
        near = self.run_sim(self.controls(20, yaw=math.radians(80)))
        self.assertTrue(all(p[3] == "alert pistol idle" or p[3] == "stand pistol idle" for p in near))
        far = self.run_sim(self.controls(20, yaw=math.radians(170)))
        self.assertIn("alert pistol turn-left", {p[3] for p in far})
        self.assertGreater(far[-1][2], math.radians(100))

    def test_a_unit_without_the_clips_is_not_simulated(self):
        self.assertIsNone(rp.simulate_biped(self.controls(3), 0, 0, 0, {}, "pistol", 5.2, 0.0))


class BakedPathTests(unittest.TestCase):
    def test_the_baked_paths_are_walkable(self):
        path = ROOT / "assets_build/a10/campaign/cinematic_paths.bin"
        if not path.exists(): self.skipTest("converted cinematic assets unavailable")
        data = path.read_bytes()
        magic, version, count = struct.unpack_from("<4sII", data)
        self.assertEqual((magic, version), (b"DCRP", 1))
        self.assertGreater(count, 20)
        offset = 12
        for _ in range(count):
            samples, clips = struct.unpack_from("<2I", data, offset); offset += 8
            names = [data[offset + 48 * k:offset + 48 * (k + 1)].split(b"\0")[0].decode() for k in range(clips)]; offset += 48 * clips
            rows = [struct.unpack_from("<3h2B", data, offset + 8 * k) for k in range(samples)]; offset += 8 * samples
            self.assertTrue(all(r[3] < clips for r in rows))
            self.assertTrue(all("idle" in n or "move" in n or "turn" in n for n in names), names)
            speed = max(math.hypot(rows[k + 1][0] - rows[k][0], rows[k + 1][1] - rows[k][1]) / 1024 for k in range(samples - 1))
            self.assertLess(speed, 0.2)                          # the fastest clip is about 0.09 wu a tick
        self.assertEqual(offset, len(data))


if __name__ == "__main__":
    unittest.main()
