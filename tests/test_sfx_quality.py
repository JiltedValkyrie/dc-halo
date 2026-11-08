"""Sound effect quality (docs/archive/audio/AUDIO.md "Sound effect quality"): the per-class rates of tools/audio/sfx_tiers.json, the AICA counter rule, the greedy plan that
keeps the steps which fit the per-BSP resident budget, and the gate of tools/assets/sfx_areas.py. No ffmpeg, no map; the data tests skip without a built map.
Run: python -m unittest tests.test_sfx_quality"""
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "audio"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import sfx_quality as sq  # noqa: E402

COUNTER = 65534
CUSTOM_SFX = "sound" + chr(92) + "sfx" + chr(92) + "ui" + chr(92) + "grunt_birthday_party"   # the one appended entry (convert_campaign.CUSTOM_SOUNDS)
FIRE, FEET, IMPACT, AMBIENT = 4, 18, 13, 33   # weapon fire, unit footsteps, object impacts, ambient nature


class TierTable(unittest.TestCase):
    def test_table_loads_and_names_known_classes(self):
        t = sq.load_tiers()
        self.assertEqual(t["rates"], {"S": 22050, "A": 16538, "B": 11025})   # S the retail rate, A = 1.5 x 11025, B the old flat rate
        self.assertEqual(t["margin_kb"], 96)
        self.assertEqual(len(t["digest"]), 16)
        for cls, tier in t["steps"]:
            self.assertIn(cls, t["class_names"].values())
            self.assertIn(tier, t["rates"])

    def test_class_ids_follow_opence_sound_classes(self):
        t = sq.load_tiers()
        for cid, name in ((0, "projectile impact"), (4, "weapon fire"), (13, "object impacts"), (18, "unit footsteps"), (19, "unit dialog"), (26, "device door"),
                          (33, "ambient nature"), (39, "first person damage"), (50, "game event")):   # sound/sound_classes.c sound_class_names
            self.assertEqual(sq.class_name(t, cid), name)

    def test_loops_vocals_and_machines_are_not_upgraded(self):
        t = sq.load_tiers()
        upgraded = {c for c, _ in t["steps"]}
        for name in ("ambient nature", "ambient machinery", "device machinery", "vehicle engine", "unit dialog", "music", "scripted effect"):
            self.assertNotIn(name, upgraded)

    def test_a_later_step_replaces_an_earlier_one(self):
        t = sq.load_tiers()
        self.assertEqual(sq.step_rates(t, [("weapon fire", "A"), ("weapon fire", "S")]), {"weapon fire": 22050})
        self.assertEqual(sq.step_rates(t, [("weapon fire", "S"), ("weapon fire", "A")]), {"weapon fire": 16538})
        self.assertEqual(sq.step_rates(t)["weapon fire"], 22050)

    def test_a_bad_table_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "t.json"
            table = json.loads((ROOT / "tools" / "audio" / "sfx_tiers.json").read_text())
            table["steps"].append(["no such class", "A"])
            path.write_text(json.dumps(table))
            with self.assertRaises(ValueError):
                sq.load_tiers(path)


class ClipRate(unittest.TestCase):
    def setUp(self):
        self.t = sq.load_tiers()
        self.rates = {"weapon fire": 22050, "unit footsteps": 16538}

    def rate(self, cls, src_rate, samples, channels=1, rates=None):
        return sq.clip_rate(self.t, cls, src_rate, samples, channels, self.rates if rates is None else rates)

    def test_class_rates_and_the_flat_floor(self):
        self.assertEqual(self.rate(FIRE, 22050, 20000), 22050)
        self.assertEqual(self.rate(FEET, 22050, 20000), 16538)
        self.assertEqual(self.rate(IMPACT, 22050, 20000), 11025)    # not in the map's rates: the old flat rate
        self.assertEqual(self.rate(AMBIENT, 22050, 20000), 11025)
        self.assertEqual(self.rate(FIRE, 22050, 20000, rates={}), 11025)   # no steps: every clip at the old rate

    def test_a_per_sound_cap_lowers_that_permutation_only(self):
        """#111 sfx_caps.json: a cap key in the class rates lowers the one permutation with that class, source rate and source samples, never raises it."""
        rates = dict(self.rates, **{sq.cap_key(FIRE, 22050, 20000): 11025})
        self.assertEqual(self.rate(FIRE, 22050, 20000, rates=rates), 11025)
        self.assertEqual(self.rate(FIRE, 22050, 20001, rates=rates), 22050)   # another clip of the class keeps the class rate
        self.assertEqual(self.rate(FIRE, 22050, 20000), 22050)                # no cap in the record: as before
        high = dict(self.rates, **{sq.cap_key(FIRE, 22050, 20000): 30000})
        self.assertEqual(self.rate(FIRE, 22050, 20000, rates=high), 22050)    # a cap above the rate changes nothing
        self.assertEqual(self.rate(FEET, 22050, 84608, rates={"unit footsteps": 16538, sq.cap_key(FEET, 22050, 84608): 11025}), 11025)   # the boom's shape: 16538 -> 11025
        self.assertEqual(self.rate(IMPACT, 22050, 20000, rates={sq.cap_key(IMPACT, 22050, 20000): 8000}), 8000)   # also below the flat floor

    def test_the_caps_file_scopes_rows_by_map(self):
        caps = json.loads(sq.CAPS_FILE.read_text(encoding="utf-8"))["caps"]
        boom = [r for r in caps if r["sound"].endswith("carrier_boom")]
        self.assertEqual(sorted((r["maps"][0], r["rate"]) for r in boom), [("c40", 8000), ("d20", 8000), ("d40", 11025)])   # Lead 2026-11-08: one row per map; c20 has a load-order fix
        self.assertEqual([len(r["maps"]) for r in boom], [1, 1, 1])
        self.assertEqual(sq.load_caps("d40"), {"cap 1 22050 84608": 11025})
        self.assertEqual(sq.load_caps("d20"), {"cap 1 22050 84608": 8000})   # her word: 8 kHz where needed
        self.assertEqual(sq.load_caps("c40"), {"cap 1 22050 84608": 8000})
        for name in ("a10", "c10", "c20"):
            self.assertEqual(sq.load_caps(name), {}, name)
        self.assertNotIn("sfx_caps", sq.TIERS_FILE.read_text(encoding="utf-8"))   # the caps never change the tier digest (every map's record)
        src = (ROOT / "tools/assets/sfx_areas.py").read_text(encoding="utf-8")
        self.assertIn("rates_sizer(tiers, {**rates, **caps}, base_rate)", src)
        self.assertEqual(src.count('plan["rates"] = {**plan["rates"], **caps}'), 2)

    def test_a_lower_source_rate_is_kept(self):
        self.assertEqual(self.rate(FIRE, 11025, 20000), 11025)
        self.assertEqual(self.rate(FIRE, 8000, 20000), 8000)
        self.assertEqual(self.rate(FEET, 16000, 20000), 16000)

    def test_stereo_stays_at_the_flat_rate(self):
        self.assertEqual(self.rate(FIRE, 44100, 20000, channels=2), 11025)   # the engine cannot play it: no bytes wasted

    def test_a_clip_that_would_pass_the_aica_counter_gets_a_lower_rate(self):
        samples = 100000   # 4.54 s at 22050: 66.1k samples at 16538 Hz is over the counter, 50.0k at 11025 Hz is not
        rate = self.rate(FEET, 22050, samples)
        self.assertGreater(rate, 11025)
        self.assertLess(rate, 16538)
        self.assertLessEqual(samples * rate / 22050 + sq.SLACK, COUNTER)

    def test_a_clip_never_drops_below_the_flat_rate_and_a_too_long_one_stays_as_it_was(self):
        samples = 140000   # 6.3 s: over the counter even at 11025 Hz (70k)
        self.assertEqual(self.rate(FIRE, 22050, samples), 11025)
        self.assertGreater(samples * 11025 / 22050, COUNTER)   # unplayable before, unplayable now: no worse

    def test_no_playable_clip_becomes_unplayable(self):
        for src in (22050, 44100, 11025, 32000):
            for samples in range(1000, 300000, 997):
                base = min(src, 11025)
                if samples * base / src > COUNTER:
                    continue   # already too long at the old rate
                for rates in (self.rates, sq.step_rates(self.t)):
                    for cls in (FIRE, FEET, IMPACT):
                        rate = self.rate(cls, src, samples, rates=rates)
                        self.assertGreaterEqual(rate, base)
                        self.assertLessEqual(rate, max(src if src < 22050 else 22050, base))
                        self.assertLessEqual(round(samples * rate / src), COUNTER, (src, samples, cls, rate))

    def test_source_samples(self):
        self.assertEqual(sq.source_samples(bytes(36 * 10), 1, 1), 640)       # Xbox ADPCM: 64 samples per 36 byte block per channel
        self.assertEqual(sq.source_samples(bytes(72 * 10), 1, 2), 640)
        self.assertEqual(sq.source_samples(bytes(2000), 0, 1), 1000)         # 16 bit PCM
        self.assertEqual(sq.source_samples(bytes(2000), 0, 2), 500)


class Records(unittest.TestCase):
    def test_modes(self):
        t = sq.load_tiers()
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(sq.start_rates(t, tmp, "off"), {})
            self.assertEqual(sq.start_rates(t, tmp, "max"), sq.step_rates(t))
            self.assertEqual(sq.start_rates(t, tmp, "record"), sq.step_rates(t))   # no record yet: every step
            (Path(tmp) / sq.QUALITY_FILE).write_text(json.dumps(dict(tiers_digest=t["digest"], class_rates={"weapon fire": 16538})))
            self.assertEqual(sq.start_rates(t, tmp, "record"), {"weapon fire": 16538})
            self.assertEqual(sq.start_rates(t, tmp, "max"), sq.step_rates(t))      # the command line wins over the record
            self.assertEqual(sq.start_rates(t, None, "record"), sq.step_rates(t))  # --out: no map folder, no record
            with self.assertRaises(ValueError):
                sq.start_rates(t, tmp, "half")

    def test_a_record_of_another_table_is_ignored(self):
        t = sq.load_tiers()
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / sq.QUALITY_FILE).write_text(json.dumps(dict(tiers_digest="0000000000000000", class_rates={"weapon fire": 16538})))
            self.assertIsNone(sq.read_record(tmp, t))
            self.assertEqual(sq.start_rates(t, tmp, "record"), sq.step_rates(t))
            (Path(tmp) / sq.QUALITY_FILE).write_text("{not json")
            self.assertIsNone(sq.read_record(tmp, t))


class Plan(unittest.TestCase):
    """A synthetic map: the worst BSP holds 1000 KB flat, every step costs a fixed amount."""
    def setUp(self):
        self.t = dict(sq.load_tiers())
        self.t["steps"] = [["weapon fire", "A"], ["unit footsteps", "A"], ["weapon reload", "A"], ["weapon fire", "S"], ["object impacts", "A"]]
        self.cost = {("weapon fire", 16538): 70, ("unit footsteps", 16538): 60, ("weapon reload", 16538): 20, ("weapon fire", 22050): 140, ("object impacts", 16538): 0}

    def total_for(self, base=1000):
        def f(rates):
            kb = base + sum(self.cost[(c, hz)] for c, hz in rates.items())
            return {"a": kb * 1024, "b": (kb - 400) * 1024}
        return f

    def test_everything_fits_with_room(self):
        plan = sq.plan_quality(self.t, self.total_for(), 2000 * 1024)
        self.assertEqual(len(plan["applied"]), 5)
        self.assertEqual(plan["rates"], {"weapon fire": 22050, "unit footsteps": 16538, "weapon reload": 16538, "object impacts": 16538})
        self.assertFalse(plan["over"] or plan["skipped"])

    def test_a_step_that_does_not_fit_is_skipped_and_a_cheaper_later_one_still_goes_in(self):
        plan = sq.plan_quality(self.t, self.total_for(), 1090 * 1024)   # 90 KB of room: fire A (70) fits, footsteps (60) does not, reload (20) does
        self.assertEqual([r["class"] + r["tier"] for r in plan["applied"]], ["weapon fireA", "weapon reloadA", "object impactsA"])
        self.assertEqual([r["class"] + r["tier"] for r in plan["skipped"]], ["unit footstepsA", "weapon fireS"])
        self.assertEqual(plan["rates"], {"weapon fire": 16538, "weapon reload": 16538, "object impacts": 16538})
        self.assertEqual(plan["worst"], 1090 * 1024)
        self.assertEqual(plan["applied"][0]["cost_bytes"], 70 * 1024)

    def test_the_worst_bsp_decides(self):
        calls = []

        def total_for(rates):
            calls.append(dict(rates))
            return {"small": 100 * 1024, "big": (1000 + (200 if rates else 0)) * 1024}
        plan = sq.plan_quality(self.t, total_for, 1100 * 1024)
        self.assertEqual(plan["rates"], {})   # the big BSP overflows with any step
        self.assertEqual(len(plan["skipped"]), 5)

    def test_over_when_the_flat_rates_do_not_fit(self):
        plan = sq.plan_quality(self.t, self.total_for(base=1800), 1700 * 1024)
        self.assertTrue(plan["over"])
        self.assertEqual(plan["rates"], {})
        self.assertEqual(plan["applied"], [])

    def test_no_area_is_fine(self):
        plan = sq.plan_quality(self.t, lambda rates: {}, 100)
        self.assertFalse(plan["over"])
        self.assertEqual(len(plan["applied"]), 5)

    def test_s_yields_a_is_the_floor(self):   # R1 (AUDIO_TIERS.md): A steps on the floor, S steps on the floor + 300 KB of yielding tiers
        floor = self.total_for()
        def f(rates, tier="A"):
            return {k: v + (300 * 1024 if tier == "S" else 0) for k, v in floor(rates).items()}
        plan = sq.plan_quality(self.t, f, 1200 * 1024)
        self.assertEqual([r["class"] + r["tier"] for r in plan["applied"]], ["weapon fireA", "unit footstepsA", "weapon reloadA", "object impactsA"])
        self.assertEqual([r["class"] + r["tier"] for r in plan["skipped"]], ["weapon fireS"])   # 1150 + 300 + 70 > 1200
        self.assertEqual(plan["worst"], 1150 * 1024)
        self.assertEqual(plan["skipped"][0]["cost_bytes"], 70 * 1024)

    def test_voices_before_upgrades(self):   # #53 (Lead 2026-11-07): A steps on the floor plus 100 KB of chatter / allies / details blocks; "floor" alone decides "over"
        floor = self.total_for()
        def f(rates, tier="A"):
            extra = 300 if tier == "S" else 0 if tier == "floor" else 100
            return {k: v + extra * 1024 for k, v in floor(rates).items()}
        plan = sq.plan_quality(self.t, f, 1200 * 1024)   # 100 KB of room after the blocks: fire A (70) and reload (20) fit, footsteps (60) does not
        self.assertEqual([r["class"] + r["tier"] for r in plan["applied"]], ["weapon fireA", "weapon reloadA", "object impactsA"])
        self.assertFalse(plan["over"])
        plan = sq.plan_quality(self.t, f, 1050 * 1024)   # the blocks alone are past the line: no upgrade, not over (they never fail a build)
        self.assertEqual(plan["applied"], [])
        self.assertFalse(plan["over"])
        self.assertTrue(sq.plan_quality(self.t, f, 900 * 1024)["over"])   # the floor itself past the line


class Gate(unittest.TestCase):
    """tools/assets/sfx_areas.py: residency at class rates and the status of a map."""
    @classmethod
    def setUpClass(cls):
        try:
            import sfx_areas
        except Exception as exc:   # numpy / the tag schema are not installed here
            raise unittest.SkipTest(f"sfx_areas not importable: {exc}")
        cls.sa = sfx_areas

    def setUp(self):
        self.t = sq.load_tiers()

    def entry(self, tag, size, rate=11025, **extra):
        return dict(tag=tag, perm="p", size=size, rate=rate, samples=size * 2, channels=1, **extra)

    def meta(self, cls, src_rate=22050, samples=20000, rate=11025):
        return dict(cls=cls, src_rate=src_rate, src_samples=samples, channels=1, rate=rate)

    def test_rates_sizer_scales_by_the_rate_ratio(self):
        size_of = self.sa.rates_sizer(self.t, {"weapon fire": 22050, "unit footsteps": 16538}, 11025)
        self.assertEqual(size_of(self.entry(1, 1000), self.meta(FIRE)), 2000)
        self.assertEqual(size_of(self.entry(1, 1000), self.meta(FEET)), 1000 * 16538 / 11025)
        self.assertEqual(size_of(self.entry(1, 1000), self.meta(IMPACT)), 1000)
        self.assertEqual(size_of(self.entry(1, 1000), None), 1000)                 # a clip baked elsewhere (ambient, vehicle, vocal)
        self.assertEqual(size_of(self.entry(1, 1000), dict(rate=11025)), 1000)     # a manifest from before the classes
        self.assertEqual(size_of(self.entry(1, 1000, rate=22050), self.meta(FIRE, rate=22050)), 1000)   # already at the rate: unchanged

    def groups(self):
        return {"common": dict(entries=[self.entry(1, 1000), self.entry(2, 3000)]), "script": dict(entries=[]),
                "a": dict(entries=[self.entry(3, 500)]), "b": dict(entries=[])}

    def play(self):
        play = self.sa.PlayGroup()
        play.add_block("foot", [dict(tag=9, data=bytes(800), rate=11025, channels=1, samples=1600, meta=self.meta(FEET))])
        play.add_block("loop", [dict(tag=10, data=bytes(200), rate=11025, channels=1, samples=400, loop=True)], ["a"])
        return play

    def test_runtime_report_counts_resident_tags_and_play_blocks_at_the_given_sizes(self):
        metas = {(1, "p"): self.meta(FIRE), (2, "p"): self.meta(IMPACT), (3, "p"): self.meta(FIRE)}
        groups, play = self.groups(), self.play()
        flat = self.sa.runtime_report(groups, ["a", "b"], play, {1, 3}, 10 ** 6, metas=metas)
        self.assertEqual(flat["a"], dict(play=800 + 200, pinned=1000 + 500, total=2500, floor=2500, blocks=0, **{"yield": 0}))   # tag 2 is not resident; the loop block is area a only
        self.assertEqual(flat["b"], dict(play=800, pinned=1000, total=1800, floor=1800, blocks=0, **{"yield": 0}))
        up = self.sa.runtime_report(groups, ["a", "b"], play, {1, 3}, 10 ** 6, self.sa.rates_sizer(self.t, {"weapon fire": 22050, "unit footsteps": 16538}, 11025), metas)
        self.assertEqual(up["a"], dict(play=1200 + 200, pinned=2000 + 1000, total=4400, floor=4400, blocks=0, **{"yield": 0}))   # footsteps 800 -> 1200, fire doubles, the loop block keeps its size
        self.assertEqual(up["b"]["total"], 1200 + 2000)

    def test_an_unplayable_clip_is_not_resident(self):
        groups = self.groups()
        groups["common"]["entries"].append(dict(self.entry(5, 9000), channels=2))
        report = self.sa.runtime_report(groups, ["a"], self.play(), {5}, 10 ** 6)
        self.assertEqual(report["a"]["pinned"], 0)

    def test_status(self):
        plan = dict(over=False, rates={"weapon fire": 16538})
        digest = self.t["digest"]
        self.assertEqual(self.sa.quality_status(plan, {"weapon fire": 16538}, digest, digest), "ok")
        self.assertEqual(self.sa.quality_status(plan, {}, digest, digest), "re-encode")                            # the audio has other rates than planned
        self.assertEqual(self.sa.quality_status(plan, {"weapon fire": 16538}, "other", digest), "re-encode")       # converted with another table
        self.assertEqual(self.sa.quality_status(plan, None, None, digest), "ok")                                   # a manifest from before the tiers
        self.assertEqual(self.sa.quality_status(dict(over=True, rates={}), {}, digest, digest), "over")

    def test_the_penalty_grows_only_when_audio_at_the_planned_rates_is_over(self):
        planned = {"weapon fire": 16538}
        line = 1632 * 1024
        self.assertEqual(self.sa.next_penalty(0, planned, planned, line + 5000, line), 5000 + 1024)             # the model missed: keep clear of it
        self.assertEqual(self.sa.next_penalty(0, {"weapon fire": 22050}, planned, line + 300 * 1024, line), 0)   # a first pass at other rates: its overflow is what the plan removes
        self.assertEqual(self.sa.next_penalty(0, None, planned, line + 5000, line), 0)                          # a manifest from before the tiers
        self.assertEqual(self.sa.next_penalty(2048, planned, planned, line - 1, line), 2048)                    # fits: the penalty stays, it does not grow
        self.assertEqual(self.sa.next_penalty(2048, planned, planned, line + 1000, line), 2048 + 1000 + 1024)

    def test_weapon_and_hud_sounds_are_resident(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            (base / "weapons.json").write_text(json.dumps({"weapons": [{"triggers": [{"effects": [{"fire": 11, "empty": 12}]}]}], "projectiles": [{"detonation_sound": 13}]}))
            hud = "sound" + chr(92) + "sfx" + chr(92) + "ui" + chr(92) + "shield_hit"
            manifest = dict(entries=[dict(pak="sfx", tag=21, sound=hud), dict(pak="sfx", tag=22, sound="sound" + chr(92) + "sfx" + chr(92) + "other"), dict(pak="dialog", tag=23, sound=hud)])
            self.assertEqual(self.sa.resident_sound_tags(base, manifest), {11, 12, 13, 21})

    def test_match_countdown_sounds_pinned_on_multiplayer_maps_only(self):   # F15 S6 HUD: src/level.c mp_level_sounds_load pins matg MP sounds 29 / 31
        from types import SimpleNamespace as NS

        def ref(index):
            return NS(cls="snd!", tag=NS(index=index))

        def fake(kind, rows):
            scn = NS(node={"type": kind})
            matg = NS(node={"multiplayer information": [{"sounds": [{"sound": ref(1000 + r) if r in rows else None} for r in range(43)]}] if rows else []})
            return NS(by_id={7: scn}, scenario_id=7, find=lambda cls: [matg] if cls == "matg" else [])

        self.assertEqual(self.sa.mp_hud_sound_tags(fake(1, range(43))), {r: 1000 + r for r in self.sa.MP_PINNED_SOUNDS})   # F15.ann: every row of every type's announcer set too
        self.assertEqual(self.sa.mp_hud_sound_tags(fake(0, range(43))), {}, "a solo scenario pins nothing: its plan stays byte for byte")
        self.assertEqual(self.sa.mp_hud_sound_tags(fake(1, ())), {}, "no multiplayer information")
        self.assertEqual(self.sa.mp_hud_sound_tags(fake(1, (29,))), {29: 1029}, "a NONE row is skipped")
        self.assertTrue({29, 31, 27} <= set(self.sa.MP_PINNED_SOUNDS))
        src = (ROOT / "tools/assets/sfx_areas.py").read_text(encoding="utf-8")
        self.assertIn("mp_pins = mp_hud_sound_tags(m)", src)
        self.assertIn("resident_tags.add(tag)", src)
        self.assertIn("is in no sfx group: the match would play it silent", src)


class Data(unittest.TestCase):
    """A built map (assets_build/<map>/audio/audio_manifest.json converted with the tiers): nothing became unplayable, the rates follow the record."""
    def maps(self):
        for name in ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"):
            audio = ROOT / "assets_build" / ("audio" if name == "a10" else f"{name}/audio")
            if (audio / "audio_manifest.json").exists():
                manifest = json.loads((audio / "audio_manifest.json").read_text())
                if "sfx_classes" in manifest.get("encoding", {}):
                    yield name, manifest

    def test_every_cap_names_one_sound_on_every_map(self):
        """#111: a cap row's signature (class, source rate, source samples) matches only its own sound's permutation on every built map, so it never lowers another clip."""
        caps = json.loads(sq.CAPS_FILE.read_text(encoding="utf-8"))["caps"]
        seen = 0
        for name, manifest in self.maps():
            for r in caps:
                hits = {(e["sound"], e["perm"]) for e in manifest["entries"] if e["pak"] == "sfx" and "cls" in e
                        and sq.cap_key(e["cls"], e["src_rate"], e["src_samples"]) == sq.cap_key(r["cls"], r["src_rate"], r["src_samples"])}
                self.assertLessEqual(hits, {(r["sound"], r["perm"])}, (name, r["sound"]))
                seen += len(hits)
        if not seen:
            self.skipTest("no built map carries a capped sound")

    def test_rates_follow_the_class_table_and_nothing_new_is_unplayable(self):
        t = sq.load_tiers()
        seen = 0
        for name, manifest in self.maps():
            classes = manifest["encoding"]["sfx_classes"]
            for e in manifest["entries"]:
                if e["pak"] != "sfx":
                    continue
                seen += 1
                if "cls" not in e:   # a sound the port appends (tools/assets/fanfare_audio.py, convert_campaign.CUSTOM_SOUNDS): encoded once at its own rate, no source class record
                    self.assertEqual(e["sound"], CUSTOM_SFX, (name, e["sound"]))
                    self.assertLessEqual(e["rate"], manifest["encoding"]["sfx_rate"], (name, e["sound"]))
                    self.assertLessEqual(e["samples"], COUNTER, (name, e["sound"]))
                    continue
                want = sq.clip_rate(t, e["cls"], e["src_rate"], e["src_samples"], e["channels"], classes, manifest["encoding"]["sfx_rate"])
                self.assertEqual(e["rate"], want, (name, e["sound"]))
                if e["samples"] > COUNTER and e["channels"] == 1:
                    self.assertGreater(e["src_samples"] * min(e["src_rate"], 11025) / e["src_rate"], COUNTER - 2, (name, e["sound"]))   # too long at the old rate already
        if not seen:
            self.skipTest("no map converted with the sfx tiers")


if __name__ == "__main__":
    unittest.main()
