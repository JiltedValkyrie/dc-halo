"""Enemy and ally vocals: the exporter (tools/assets/aivox.py), the audio split (tools/audio/convert_audio.py category, split_dialog),
the sfx index integration and the runtime table (src/aivox.c, host tested with tests/aivox_test.c).
Synthetic data only, except two checks that read the user's built a10 files when they exist. Run: python -m unittest tests.test_aivox"""
import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
from opence_path import UNAVAILABLE, opence_file  # noqa: E402

OPENCE = opence_file("units/dialogue_definitions.c")   # None: OPENCE_SOURCE unset or missing


def load(name, folder="assets"):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / folder / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


av = load("aivox")
sa = load("sfx_areas")
ca = load("convert_audio", "audio")

GRUNT, MARINES = 10, (11, 12, 13, 14)


def clip_entries(tag, sizes, pak="aivox", channels=1, samples=None):
    return [dict(tag=tag, perm=f"p{i}", size=s, offset=0, rate=11025, channels=channels, samples=samples or s * 2, pak=pak, gain=1.0)
            for i, s in enumerate(sizes)]


def source():
    """grunt (idle chatter), four marines sharing a pool, three BSPs."""
    grunt_slots = {0: 100, 1: 101, 6: 106, 10: 110, 11: 111, 15: 115, 39: 139, 96: 196, 101: 201, 108: 208, 110: 210}
    marine_slots = {6: 306, 14: 314, 15: 315, 96: 396, 101: 391, 108: 308}
    voices = {GRUNT: dict(path="sound\\dialog\\grunt\\grunt", slots=grunt_slots)}
    for i, m in enumerate(MARINES):
        voices[m] = dict(path=f"sound\\dialog\\marines\\m{i}\\m{i}", slots={v: t + 1000 * (i + 1) for v, t in marine_slots.items()})
    units = {"characters\\grunt\\grunt": [GRUNT], "characters\\marine\\marine": list(MARINES)}
    variants = {500: dict(unit="characters\\grunt\\grunt", idle=(3.0, 7.0, 2.0, 5.0)),
                501: dict(unit="characters\\marine\\marine", idle=(0.0, 0.0, 0.0, 0.0))}
    bsp_variants = {"a": {500: 2, 501: 1}, "b": {501: 3}, "c": {500: 1}}
    return dict(voices=voices, units=units, variants=variants, bsp_variants=bsp_variants)


def sounds_and_entries(src, sizes=(900, 500, 700, 300)):
    sounds, entries = {}, {}
    for v in src["voices"].values():
        for tag in v["slots"].values():
            sounds[tag] = dict(cls="unit dialog", ms=1500, channels=1, versions=[], chunked=0, path=f"t{tag}")
            entries[tag] = clip_entries(tag, sizes)
    return sounds, entries


class TrueCount(unittest.TestCase):
    def test_counts_win(self):
        self.assertEqual(av.squad_rows(2, 3, 9, "e", "s", set()), 3)

    def test_empty_counts_place_none(self):
        self.assertEqual(av.squad_rows(0, 0, 9, "e", "s", set()), 0)

    def test_script_filled_keeps_locations(self):
        self.assertEqual(av.squad_rows(0, 0, 9, "e", "s", {"e"}), 9)
        self.assertEqual(av.squad_rows(0, 0, 9, "e", "s", {"e/s"}), 9)
        self.assertEqual(av.squad_rows(0, 0, 9, "e", "s", {"e/other"}), 0)

    def test_script_destinations_only(self):
        calls = [("ai_attach", ["unit", "a/1"]), ("ai_migrate", ["from", "b"]), ("ai_migrate_and_speak", ["from", "c", "x"]),
                 ("ai_migrate_by_unit", ["u", "d"]), ("ai_spawn_actor", ["e/2"]), ("ai_attach_free", ["unit", "f"]), ("ai_place", ["g"])]
        self.assertEqual(av.script_filled_squads(calls), {"a/1", "b", "c", "d", "e/2"})


class Lookup(unittest.TestCase):
    def test_table_matches_opence(self):
        if OPENCE is None:
            self.skipTest(UNAVAILABLE)
        text = OPENCE.read_text(encoding="utf-8", errors="replace")
        body = text[text.index("dialogue_vocalization_lookup[NUMBER_OF_DIALOGUE_VOCALIZATION_TYPES]"):]
        body = body[body.index("{"):body.index("};")]
        values = [-1 if x == "NONE" else int(x) for x in re.findall(r"NONE|\d+", body)]
        self.assertEqual(tuple(values), av.LOOKUP)

    def test_resolve_follows_the_table_and_never_loops(self):
        slots = {15: 1, 6: 2}
        self.assertEqual(av.resolve_slot(slots, 15), (15, True))
        self.assertEqual(av.resolve_slot(slots, 14), (15, False), "death quiet falls back to death violent (14 -> 15)")
        self.assertEqual(av.resolve_slot(slots, 7), (6, False), "pain major falls back to pain minor")
        self.assertEqual(av.resolve_slot(slots, 8), (6, False), "pain shield too")
        self.assertEqual(av.resolve_slot({}, 14), None)
        self.assertEqual(av.resolve_slot({6: 1}, 108), None, "108 -> 108 is a self reference: the walk ends")
        self.assertEqual(av.resolve_slot({108: 1}, 110), (108, False), "found_enemy falls back to the new-enemy line")
        self.assertEqual(av.resolve_slot({53: 1}, 93), None, "93 -> 93")
        self.assertEqual(av.resolve_slot({1: 1}, 0), (1, False), "idle noncombat falls back to idle combat")


class Build(unittest.TestCase):
    def setUp(self):
        self.src = source()
        self.sounds, self.entries = sounds_and_entries(self.src)
        self.plan = av.load_plan()

    def build(self, **kw):
        return av.build(self.src, self.sounds, self.entries, kw.pop("plan", self.plan), **kw)

    def test_default_plan_only_names_hooked_slots(self):
        self.assertTrue(set(self.plan["slots"]) <= set(av.SLOT_NAMES))
        for gone in (115, 178, 179, 182, 111):
            self.assertNotIn(gone, self.plan["slots"], "slots the port cannot raise are not exported")

    def test_voices_residency_and_marine_rotation(self):
        m = self.build()
        by_name = {v["udlg"]: v for v in m["voices"]}
        self.assertEqual(by_name[GRUNT]["bsps"], ["a", "c"])
        # two of four marine voices per BSP, rotating over the BSP order so every voice is heard somewhere
        marines = {u: by_name[u]["bsps"] for u in MARINES if u in by_name}
        self.assertEqual(marines, {11: ["a"], 12: ["a", "b"], 13: ["b"]})
        self.assertNotIn(14, by_name, "a voice no BSP loads is not exported")
        for b in ("a", "b"):
            self.assertEqual(sum(b in v["bsps"] for u, v in by_name.items() if u in MARINES), 2)
        self.assertTrue(all(v["pool"] == 1 for u, v in by_name.items() if u in MARINES))
        self.assertEqual(by_name[GRUNT]["pool"], 0)

    def test_marine_count_follows_the_plan(self):
        plan = dict(self.plan, marine_voices_per_bsp=1)
        m = self.build(plan=plan)
        marines = [v for v in m["voices"] if v["udlg"] in MARINES]
        self.assertEqual(sorted(sum(b in v["bsps"] for v in marines) for b in ("a", "b")), [1, 1])

    def test_slots_resolve_through_the_lookup(self):
        m = self.build()
        grunt = next(v for v in m["voices"] if v["udlg"] == GRUNT)
        slots = {s["voc"]: s for s in grunt["slots"]}
        self.assertEqual(slots[6]["tag"], 106)
        self.assertTrue(slots[6]["exact"])
        self.assertEqual(slots[7]["tag"], 106, "7 pain major falls back to 6")
        self.assertFalse(slots[7]["exact"])
        self.assertEqual(slots[14]["tag"], 115, "death quiet falls back to death violent")
        self.assertEqual(slots[18]["tag"], 115, "death instant -> 14 -> 15")
        self.assertEqual(slots[19]["tag"], 115, "death flying -> 15")
        self.assertEqual(slots[39]["tag"], 139)
        self.assertEqual(slots[110]["tag"], 210)
        self.assertEqual(slots[8]["tag"], 106, "pain shield has no sound of its own: the baked fallback is pain minor")
        self.assertEqual(slots[0]["ticks"], 1500 * 30 // 1000, "sound_timer = longest permutation ms * 30 / 1000")

    def test_idle_slots_need_idle_bounds(self):
        m = self.build()
        grunt = next(v for v in m["voices"] if v["udlg"] == GRUNT)
        self.assertIn(0, [s["voc"] for s in grunt["slots"]])
        self.assertIn(1, [s["voc"] for s in grunt["slots"]])
        marine = next(v for v in m["voices"] if v["udlg"] == 11)
        self.assertNotIn(0, [s["voc"] for s in marine["slots"]], "marines never chatter (actor bounds 0/0)")
        self.assertNotIn(1, [s["voc"] for s in marine["slots"]])
        self.src["variants"][500]["idle"] = (3.0, 7.0, 0.0, 0.0)   # no combat chatter: slot 1 goes
        m = self.build()
        grunt = next(v for v in m["voices"] if v["udlg"] == GRUNT)
        self.assertNotIn(1, [s["voc"] for s in grunt["slots"]])
        # slot 0 still resolves to the voice's own 0
        self.assertEqual([s["tag"] for s in grunt["slots"] if s["voc"] == 0], [100])

    def test_shortest_versions_and_playable_only(self):
        self.entries[106] = clip_entries(106, [900, 500, 700, 300])
        m = self.build()
        grunt = next(v for v in m["voices"] if v["udlg"] == GRUNT)
        sizes = [e["size"] for e in grunt["tags"][106]]
        self.assertEqual(sizes, [300, 500], "cap 2 for pain minor: the two shortest")
        self.entries[139] = clip_entries(139, [400], samples=70000) + clip_entries(139, [800])   # one clip over 65534 samples
        m = self.build()
        grunt = next(v for v in m["voices"] if v["udlg"] == GRUNT)
        self.assertEqual([e["size"] for e in grunt["tags"][139]], [800], "a clip the engine cannot play is dropped")
        self.entries[139] = clip_entries(139, [400], channels=2)
        m = self.build()
        grunt = next(v for v in m["voices"] if v["udlg"] == GRUNT)
        self.assertNotIn(139, grunt["tags"], "stereo is dropped")
        self.assertNotIn(39, [s["voc"] for s in grunt["slots"]], "and its slot with it")

    def test_a_slot_not_in_the_map_is_skipped(self):
        del self.sounds[210]
        m = self.build()
        grunt = next(v for v in m["voices"] if v["udlg"] == GRUNT)
        self.assertNotIn(110, [s["voc"] for s in grunt["slots"]])

    def test_variants_and_bank_cap(self):
        m = self.build()
        rows = {r["actv"]: r for r in m["variants"]}
        self.assertEqual(rows[500]["pool"], 0)
        self.assertEqual(rows[500]["idle"], (30, 70, 20, 50))
        self.assertEqual(rows[501]["voice"], 255)
        self.assertEqual(rows[501]["pool"], 1)
        names = [v["name"] for v in m["voices"]]
        self.assertEqual(rows[500]["voice"], names.index(next(v["name"] for v in m["voices"] if v["udlg"] == GRUNT)))
        big = dict(self.plan, bank_cap_kb=1)
        self.entries = {t: clip_entries(t, [60000, 50000], samples=30000) for t in self.entries}
        with self.assertRaises(av.ExportError):
            self.build(plan=big)

    def test_optional_slots_are_dropped_before_the_export_fails(self):
        # 96 (friend died) and 101 (friend killed by player) only add variety: a BSP over the AICA bank cap loses them (largest-first order of the plan), not the export
        full = self.build()
        self.assertIn(96, {s["voc"] for v in full["voices"] for s in v["slots"]})
        self.assertEqual(full["dropped"], [])
        cap = max(full["bsp_bytes"].values())
        lean = self.build(plan=dict(self.plan, slots={k: v for k, v in self.plan["slots"].items() if k not in (96, 101)}))
        self.assertLess(max(lean["bsp_bytes"].values()), cap, "the optional lines cost bytes")
        limit_kb = (max(lean["bsp_bytes"].values()) + 1023) // 1024
        plan = dict(self.plan, bank_cap_kb=limit_kb)
        try:
            m = self.build(plan=plan)
        except av.ExportError:
            self.fail("a plan that fits without the optional slots must export")
        self.assertTrue(m["dropped"], "something was dropped to fit")
        self.assertTrue(all(voc in (96, 101) for _, voc in m["dropped"]))
        self.assertTrue(all(n <= limit_kb * 1024 for n in m["bsp_bytes"].values()))
        with self.assertRaises(av.ExportError):
            self.build(plan=dict(plan, bank_cap_kb=1))

    def test_bsp_filter(self):
        m = self.build(bsp_filter={"a"})
        self.assertEqual({b for v in m["voices"] for b in v["bsps"]}, {"a"})
        self.assertFalse(any(v["bsps"] == ["b"] for v in m["voices"]))

    def test_block_names_are_valid_and_unique(self):
        used = set()
        names = [av.block_name(s, used) for s in ("grunt", "grunt", "a" * 40, "Odd Name!", "", "m0")]
        self.assertEqual(len(set(names)), len(names))
        self.assertTrue(all(sa.BLOCK_NAME.match(n) for n in names), names)


class Dcav(unittest.TestCase):
    def test_roundtrip_and_layout(self):
        src = source()
        sounds, entries = sounds_and_entries(src)
        m = av.build(src, sounds, entries, av.load_plan())
        blob = av.pack_dcav(m)
        self.assertEqual(blob[:4], b"DCAV")
        nv, ns, nr = len(m["voices"]), sum(len(v["slots"]) for v in m["voices"]), len(m["variants"])
        self.assertEqual(len(blob), 20 + nv * 24 + ns * 8 + nr * 12)
        back = av.read_dcav(blob)
        self.assertEqual([v["name"] for v in back["voices"]], [v["name"] for v in m["voices"]])
        self.assertEqual(sum(v["count"] for v in back["voices"]), ns)
        self.assertEqual({v["pool"] for v in back["voices"]}, {0, 1})
        self.assertEqual([r["actv"] for r in back["variants"]], [500, 501])
        first = back["voices"][0]
        self.assertTrue(all(0 <= s["voc"] < 209 for s in back["slots"][first["first"]:first["first"] + first["count"]]))
        with self.assertRaises(ValueError):
            av.read_dcav(blob[:-1])

    def test_blocks_go_through_the_sfx_index_builder(self):
        src = source()
        sounds, entries = sounds_and_entries(src)
        m = av.build(src, sounds, entries, av.load_plan())
        for v in m["voices"]:
            for es in v["tags"].values():
                for e in es:
                    e["data"] = bytes([e["size"] & 255]) * e["size"]
        blocks, clips = av.play_blocks_json(m, "aivox/clips.dat")
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            (base / "aivox").mkdir()
            (base / "aivox" / "clips.dat").write_bytes(clips)
            blocks_file = base / "play_blocks_aivox.json"
            blocks_file.write_text(json.dumps(blocks), encoding="utf-8")
            play = sa.PlayGroup()
            sa.load_play_blocks(blocks_file, base, {}, b"", play)
            want = []   # AICA tiers: each voice's own block (involuntary), then its chatter block when it has one
            for v in m["voices"]:
                own, chat = av.chatter_split(v)
                want += [v["name"]] + ([v["name"] + av.CHATTER_SUFFIX] if chat else [])
            self.assertEqual([b["name"] for b in play.blocks], want)
            self.assertEqual(sorted(play.tags), sorted(t for v in m["voices"] for t in v["tags"]))
            self.assertTrue(all(e["offset"] % 32 == 0 for e in play.entries), "every clip is 32 byte aligned")
            areas = ["a", "b", "c"]
            groups = {"common": dict(entries=[]), "script": dict(entries=[]), "a": dict(entries=[]), "b": dict(entries=[]), "c": dict(entries=[]),
                      "play": play.group()}
            preload = {a: dict(entries=[]) for a in areas}
            index = base / "sfx_index.bin"
            sa.write_index(index, groups, preload, areas, play.blocks)
            data = index.read_bytes()
            self.assertEqual(data[:4], b"DCSX")
            masks = {v["name"]: v["bsps"] for v in m["voices"]}
            report = sa.runtime_report(groups, areas, play, set(), 10 ** 9)
            for a in areas:
                want = sum(sum(e["size"] for es in v["tags"].values() for e in es) for v in m["voices"] if a in v["bsps"])
                self.assertEqual(report[a]["play"], want, f"area {a}: play bytes are the voices that load there")
            self.assertEqual(masks[next(iter(masks))][0] in areas, True)

    def test_allies_are_flagged_and_yield(self):   # T4a (the lead's ruling 2026-10-31, AUDIO_TIERS.md)
        path = lambda *parts: "\\".join(("sound", "dialog") + parts)
        self.assertTrue(av.is_ally(path("marines", "aussie", "conditional", "aussie")))
        self.assertTrue(av.is_ally(path("captain", "captain")) and av.is_ally(path("crewman", "conditional", "crewman")))
        self.assertTrue(av.is_ally(path("sarge2", "conditional", "sarge2")) and av.is_ally(path("sargeant", "conditional", "sargeant")))
        for enemy in ("elite", "grunt", "flood", "monitor", "jackal", "hunter"):
            self.assertFalse(av.is_ally(path(enemy, enemy)), enemy)
        model = dict(voices=[dict(name="v_aussie", path=path("marines", "aussie", "aussie"), pool=1, slots=[], bsps=["a"]),
                             dict(name="v_grunt", path=path("grunt", "grunt"), pool=0, slots=[], bsps=["a"])], variants=[])
        back = av.read_dcav(av.pack_dcav(model))
        self.assertEqual([v["ally"] for v in back["voices"]], [True, False])
        self.assertTrue(sa.yield_block(dict(name="v_aussie", ally=True)) and not sa.yield_block(dict(name="v_grunt")))
        self.assertIn("#define AIVOX_VOICE_ALLY 1u", (ROOT / "src/aivox.h").read_text(encoding="utf-8"))

    def test_chatter_split(self):
        """AICA tiers: pain / scream / death clips stay in the voice's own block (tier 2), the rest go to <name>_c (tier 4); names fit 15 with the suffix."""
        src = source()
        sounds, entries = sounds_and_entries(src)
        m = av.build(src, sounds, entries, av.load_plan())
        for v in m["voices"]:
            own, chat = av.chatter_split(v)
            self.assertEqual(sorted(own + chat), sorted(v["tags"]))
            inv = {s["tag"] for s in v["slots"] if s["voc"] in av.INVOLUNTARY}
            if inv:
                self.assertEqual(set(own), inv & set(v["tags"]))
            self.assertLessEqual(len(v["name"] + av.CHATTER_SUFFIX), 15)
            self.assertTrue(av.NAME_OK.match(v["name"] + av.CHATTER_SUFFIX))
        self.assertEqual(av.INVOLUNTARY, frozenset((6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 39)))
        c = (ROOT / "src" / "aivox.c").read_text(encoding="utf-8")
        self.assertIn('snprintf(name, sizeof(name), "%s_c", v->block);', c)

    def test_side_files_are_all_read(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            for name in ("play_blocks.json", "play_blocks_aivox.json", "play_blocks_zeta.json", "play_tags_aivox.json", "other.json"):
                (d / name).write_text("{}", encoding="utf-8")
            self.assertEqual([p.name for p in sa.play_side_files(d, "play_blocks")],
                             ["play_blocks.json", "play_blocks_aivox.json", "play_blocks_zeta.json"])
            self.assertEqual([p.name for p in sa.play_side_files(d, "play_tags")], ["play_tags_aivox.json"])


class Split(unittest.TestCase):
    """convert_audio's class 19 -> aivox pak, and the move out of an old dialog.bin."""

    def test_category(self):
        self.assertEqual(ca.category("sound\\dialog\\grunt\\grunt", 19), "aivox")
        self.assertEqual(ca.category("sound\\dialog\\a10\\line", 44), "dialog", "scripted dialogue stays in the stream pak")
        self.assertEqual(ca.category("sound\\dialog\\a10\\line"), "dialog")
        self.assertEqual(ca.category("sound\\music\\x", 0), "music")
        self.assertEqual(ca.category("sound\\sinomatixx_foley\\x", 0), "cutscene")
        self.assertEqual(ca.category("sound\\weapons\\x", 7), "sfx")
        self.assertEqual(ca.category("sound\\other\\vocal", 19), "aivox", "class decides, not the folder")

    def fixture(self, tmp):
        audio = Path(tmp) / "audio"
        audio.mkdir()
        entries, pak = [], bytearray()
        for tag, name in ((1, "vocal one"), (2, "vocal two"), (3, "scripted line"), (4, "shared line"), (5, "scripted two")):
            pak += b"\0" * (-len(pak) % 32)
            data = bytes([tag]) * 64
            entries.append(dict(sound=name, tag=tag, perm="0", gain=1.0, skip=0.0, pak="dialog", offset=len(pak), size=64, rate=11025,
                                channels=1, samples=128, rms=1, peak=1))
            pak += data
        (audio / "dialog.bin").write_bytes(bytes(pak))
        for name in ("music", "cutscene", "sfx"):
            (audio / f"{name}.bin").write_bytes(b"")
        (audio / "audio_manifest.json").write_text(json.dumps(dict(map="test", entries=entries, loops=[], source_sound_duration_ms={})), encoding="utf-8")
        return audio

    def test_split_moves_only_class_19_and_rebuilds_the_index(self):
        import build_dialogue   # split_dialog rebuilds the index with it; the fixture's map "test" has no snd! tags, so its mouth curves are stubbed
        curves = lambda manifest: {(e["tag"], e["perm"]): bytes([e["tag"]]) * 2 for e in manifest["entries"]}  # noqa: E731
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(build_dialogue, "source_mouth_curves", curves), \
                mock.patch.object(build_dialogue, "source_gain_modifiers", lambda manifest: {}), \
                mock.patch.object(build_dialogue, "source_dialogue_classes", lambda manifest: set()),                 mock.patch.object(build_dialogue, "source_sound_priorities", lambda manifest: {}):
            audio = self.fixture(tmp)
            moved = av.split_dialog(audio, {1, 2, 4}, scripted={4})
            self.assertEqual(moved, 2, "tag 4 is class 19 but a script plays it: it stays")
            manifest = json.loads((audio / "audio_manifest.json").read_text(encoding="utf-8"))
            paks = {e["tag"]: e["pak"] for e in manifest["entries"]}
            self.assertEqual(paks, {1: "aivox", 2: "aivox", 3: "dialog", 4: "dialog", 5: "dialog"})
            dialog, aivox_bin = (audio / "dialog.bin").read_bytes(), (audio / "aivox.bin").read_bytes()
            for e in manifest["entries"]:
                blob = aivox_bin if e["pak"] == "aivox" else dialog
                self.assertEqual(e["offset"] % 32, 0)
                self.assertEqual(blob[e["offset"]:e["offset"] + e["size"]], bytes([e["tag"]]) * 64, f"tag {e['tag']} keeps its bytes")
            self.assertLess(len(dialog), 5 * 96)
            index = (audio / "dialogue_index.bin").read_bytes()
            magic, version, rows, loops, entry_size, loop_size = struct.unpack_from("<4s5I", index)
            self.assertEqual((magic, version, rows), (b"DCDL", 4, 3), "the stream index lists only what dialog.bin still holds")
            tags = sorted(struct.unpack_from("<I", index, 24 + i * entry_size)[0] for i in range(rows))
            self.assertEqual(tags, [3, 4, 5])
            tail = 24 + rows * entry_size + loops * loop_size + loops * 8
            for i in range(rows):   # each kept permutation still points at its own curve
                tag, mouth, count = (struct.unpack_from("<I", index, 24 + i * entry_size)[0],
                                     *struct.unpack_from("<II", index, 24 + i * entry_size + 24))
                self.assertEqual(index[tail + mouth:tail + mouth + count], bytes([tag]) * 2)
            self.assertEqual(av.split_dialog(audio, {1, 2, 4}, scripted={4}), 0, "idempotent")

    def test_split_refuses_without_proof(self):
        with tempfile.TemporaryDirectory() as tmp:
            audio = self.fixture(tmp)
            before = (audio / "dialog.bin").read_bytes()
            self.assertEqual(av.split_dialog(audio, {1, 2}, scripted=None), 0, "no runtime_audit.json: nothing moves")
            self.assertEqual((audio / "dialog.bin").read_bytes(), before)
            self.assertFalse((audio / "aivox.bin").exists())

    def test_scripted_tags_come_from_the_campaign_audit(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            self.assertIsNone(av.scripted_sound_tags(d), "no audit: cannot prove")
            (d / "campaign").mkdir()
            (d / "campaign" / "runtime_audit.json").write_text(json.dumps(dict(sound_tags=[7, 8], music_tags=[9])), encoding="utf-8")
            self.assertEqual(av.scripted_sound_tags(d), {7, 8, 9})


class ExportGate(unittest.TestCase):
    """aivox.export on a map folder (halotags.ROOT patched; no game data, no tag reading is reached)."""

    def setUp(self):
        import halotags
        self.ht = halotags
        self.old_root = halotags.ROOT
        self.tmp = tempfile.TemporaryDirectory()
        halotags.ROOT = Path(self.tmp.name)
        self.map = Path(self.tmp.name) / "assets_build" / "zz"
        (self.map / "audio").mkdir(parents=True)
        (self.map / "sfx").mkdir()
        (self.map / "aivox").mkdir()
        for f in (self.map / "sfx" / "aivox.bin", self.map / "sfx" / "play_blocks_aivox.json", self.map / "aivox" / "clips.dat"):
            f.write_bytes(b"stale")

    def tearDown(self):
        self.ht.ROOT = self.old_root
        self.tmp.cleanup()

    def stale(self):
        return [f.exists() for f in (self.map / "sfx" / "aivox.bin", self.map / "sfx" / "play_blocks_aivox.json", self.map / "aivox" / "clips.dat")]

    def test_no_audio_no_vocals(self):
        self.assertIsNone(av.export("zz"))
        self.assertEqual(self.stale(), [False, False, False], "stale outputs go, they would be staged with the wrong index")

    def test_a_map_without_spawns_has_no_vocals_and_keeps_its_audio(self):
        (self.map / "audio" / "audio_manifest.json").write_text(json.dumps(dict(map="zz", entries=[], loops=[])), encoding="utf-8")
        (self.map / "audio" / "dialog.bin").write_bytes(b"x" * 64)
        for audit in (None, dict(spawns=[])):   # no audit at all, and an audit of an Alpha map
            (self.map / "campaign").mkdir(exist_ok=True)
            path = self.map / "campaign" / "runtime_audit.json"
            path.unlink(missing_ok=True)
            if audit is not None:
                path.write_text(json.dumps(audit), encoding="utf-8")
            for f in (self.map / "sfx" / "aivox.bin",):
                f.write_bytes(b"stale")
            self.assertIsNone(av.export("zz"))
            self.assertFalse((self.map / "sfx" / "aivox.bin").exists())
            self.assertEqual((self.map / "audio" / "dialog.bin").read_bytes(), b"x" * 64, "an Alpha map's dialog.bin is not split")


class Wiring(unittest.TestCase):
    def test_pipelines_run_aivox_between_audio_and_the_indexes(self):
        build_map = load("build_map")
        order = list(build_map.A10_STEPS)
        self.assertLess(order.index("audio"), order.index("aivox"))
        # aivox gates on campaign/runtime_audit.json and reads cinematics.bin: before them a clean build exports no vocals at all
        for needed in ("campaign-runtime", "cinematics"):
            self.assertLess(order.index(needed), order.index("aivox"), f"{needed} writes a file aivox.py needs")
        self.assertLess(order.index("aivox"), order.index("sfx"))
        steps = list(build_map.steps("a30"))
        self.assertLess(steps.index("audio"), steps.index("aivox"))
        self.assertLess(steps.index("aivox"), steps.index("sfx"))

    def test_nothing_of_the_exporter_but_aivox_bin_reaches_the_disc(self):
        build_map = load("build_map")
        self.assertTrue(build_map.disc_file(Path("assets_build/a10/sfx/aivox.bin")))
        self.assertTrue(build_map.disc_file(Path("assets_build/a10/sfx/sfx_play.bin")))
        self.assertFalse(build_map.disc_file(Path("assets_build/a10/sfx/play_blocks_aivox.json")))
        self.assertFalse(build_map.disc_file(Path("assets_build/a10/aivox/plan.json")))
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        text = text[text.index("def stage_a10_disc("):text.index("def main(")]
        self.assertIn("disc_sfx_files(a / \"sfx\")", text, "staging copies the sfx/*.bin of disc_sfx_files only: clips.dat lives in aivox/ and stays on the PC")
        with tempfile.TemporaryDirectory() as tmp:   # what that function takes: the paks, not the json side files and not the PC-only charge loop
            sfx = Path(tmp)
            for name in ("aivox.bin", "sfx_play.bin", "sfx_common.bin", "weapon_charge.bin", "play_blocks_aivox.json"):
                (sfx / name).write_bytes(b"x")
            self.assertEqual({f.name for f in build_map.disc_sfx_files(sfx)}, {"aivox.bin", "sfx_play.bin", "sfx_common.bin"})

    def test_audio_dependencies_still_reject_a_missing_scripted_sound(self):
        build_map = load("build_map")
        with tempfile.TemporaryDirectory() as tmp:
            staged = Path(tmp)
            with self.assertRaises(ValueError) as caught:
                build_map.audio_dependencies(staged, {123}, set(), set())
            self.assertIn("123", str(caught.exception))


class RealData(unittest.TestCase):
    """The a10 files the user's build made, when they exist (read only)."""
    SFX = ROOT / "assets_build" / "a10" / "sfx"

    def test_built_table_matches_the_blocks(self):
        table, blocks = self.SFX / "aivox.bin", self.SFX / "play_blocks_aivox.json"
        if not (table.exists() and blocks.exists()):
            self.skipTest("a10 vocals not exported")
        back = av.read_dcav(table.read_bytes())
        data = json.loads(blocks.read_text(encoding="utf-8"))
        own = [b["name"] for b in data["blocks"] if not b["name"].endswith(av.CHATTER_SUFFIX)]   # F130: <voice>_c holds the chatter half
        self.assertEqual(sorted(v["name"] for v in back["voices"]), sorted(own))
        by_name = {b["name"]: b for b in data["blocks"]}
        for v in back["voices"]:
            tags = {e["tag"] for n in (v["name"], v["name"] + av.CHATTER_SUFFIX) if n in by_name for e in by_name[n]["entries"]}
            slots = back["slots"][v["first"]:v["first"] + v["count"]]
            self.assertTrue(slots and {s["tag"] for s in slots} <= tags, f"{v['name']}: every slot's sound is in the voice's block")
        self.assertTrue(all(b["bsps"] for b in data["blocks"]))

    def test_dialog_pak_no_longer_holds_unit_dialog(self):
        manifest = ROOT / "assets_build" / "audio" / "audio_manifest.json"
        if not manifest.exists() or not (ROOT / "assets_build" / "audio" / "aivox.bin").exists():
            self.skipTest("a10 audio not split")
        rows = json.loads(manifest.read_text(encoding="utf-8"))["entries"]
        in_dialog = [e for e in rows if e["pak"] == "dialog" and e["sound"].lower().startswith("sound\\dialog\\") and
                     any(w in e["sound"].lower() for w in ("\\conditional\\", "\\combat2\\"))]
        self.assertEqual(in_dialog, [], "unit vocalizations moved out of the CD stream pak")


class HostC(unittest.TestCase):
    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        src = source()
        sounds, entries = sounds_and_entries(src)
        model = av.build(src, sounds, entries, av.load_plan())
        with tempfile.TemporaryDirectory() as tmp:
            table = Path(tmp) / "aivox.bin"
            table.write_bytes(av.pack_dcav(model))
            exe = Path(tmp) / "aivox_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/aivox_test.c"),
                            str(ROOT / "src/aivox.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(table)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertNotIn("FAIL", run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)

    def test_makefile_picks_up_aivox(self):
        self.assertIn("$(wildcard src/*.c)", (ROOT / "Makefile").read_text(encoding="utf-8"))
        self.assertTrue((ROOT / "src/aivox.c").exists())

    def test_vocals_row_at_every_level_exit(self):
        """#111: one VOCALS row a load, after the LEVEL EXIT row, never for a forced exit (no load); the counts live in aivox_t (aivox_reset clears them)."""
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        row = level.index("if(!forced_status) aivox_vocals_row(&aivox);")
        self.assertLess(level.index('printf("LEVEL EXIT: %s status %d (%s)\\n"'), row)
        self.assertEqual(level.count("aivox_vocals_row("), 1)
        c = (ROOT / "src/aivox.c").read_text(encoding="utf-8")
        self.assertIn('"VOCALS: played %lu, dropped %lu"', c)
        self.assertIn('"; %s pain %u death %u"', c)


if __name__ == "__main__":
    unittest.main()
