"""Dialogue, music and unit vocals of the compiled campaign maps after a30 (docs/archive/audio/AUDIO.md "Dialogue and music on a50, b30, b40").
The build-table tests run anywhere; the data tests read the user's built map (assets_build/<map>) and skip without it.
Run: python -m unittest tests.test_campaign_audio"""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import aivox  # noqa: E402
import build_dialogue  # noqa: E402
import discography_pack as dp  # noqa: E402
import build_map as bm  # noqa: E402

# map -> (map id of src/map.c, music loops of the index, voices, audio MB limit of the staged streams)
MAPS = {"a50": (2, 24, 9, 45), "b30": (3, 14, 6, 40), "b40": (4, 17, 7, 40)}
DISC_MB = 700            # one release disc (docs/archive/campaign/MAPS.md)


def built(name):
    root = ROOT / "assets_build" / name
    return (root / "audio" / "dialogue_index.bin").exists() and (root / "campaign" / "runtime_audit.json").exists()


class BuildTableTests(unittest.TestCase):
    def test_every_map_builds_every_audio_category_then_stitches_and_indexes(self):
        for name in MAPS:
            self.assertIn(name, bm.DIALOGUE_MAPS)
            table = bm.steps(name)
            at = table["audio"].index("--map")
            self.assertEqual(table["audio"][at:at + 2], ["--map", name], name)       # no --categories sfx: music, dialog, cutscene and aivox too (--aivox-rate may follow)
            self.assertNotIn("--categories", table["audio"], name)
            order = list(table)
            self.assertEqual(order[order.index("audio") + 1:order.index("audio") + 3], ["stitch-music", "dialogue"], name)
            self.assertLess(order.index("dialogue"), order.index("aivox"), name)
            self.assertEqual(table["dialogue"][-2:], ["--audio", f"assets_build/{name}/audio"], name)

    def test_c10_streams_its_full_audio(self):
        """c10 (2026-10-29): every category like a50 / b30 / b40: dialogue, the scenes' audio with lip sync, music, unit vocals."""
        import ambient_bank
        import sfx_areas
        self.assertIn("c10", bm.DIALOGUE_MAPS)
        self.assertNotIn("c10", bm.DIALOGUE_CATEGORIES)
        self.assertNotIn("c10", aivox.NO_VOCALS_YET)
        table = bm.steps("c10")
        self.assertEqual(table["audio"][-4:], ["--map", "c10", "--aivox-rate", "8000"])   # her ok 11-08: the 8 kHz enemy voices (AIVOX_RATE_MAPS)
        order = list(table)
        self.assertEqual(order[order.index("audio") + 1:order.index("audio") + 3], ["stitch-music", "dialogue"])
        self.assertIn("c10", sfx_areas.CAMPAIGN_MAPS)
        self.assertIn("c10", ambient_bank.CAMPAIGN_MAPS)

    def test_sfx_reencode_gets_one_second_pass(self):
        """sfx_areas.py exit 2 (re-encode at the planned class rates, the c10 bake 2026-10-30): build() runs the audio steps up to sfx once more."""
        from unittest import mock
        import subprocess
        calls = []

        def fake_run(command):
            calls.append(command)
            if command[0].endswith("sfx_areas.py") and sum(1 for c in calls if c[0].endswith("sfx_areas.py")) == 1:
                raise subprocess.CalledProcessError(2, command)
        with mock.patch.object(bm, "run", fake_run), mock.patch.object(bm, "record_bake", lambda *a: None), mock.patch.object(bm, "check_cs_patch", lambda n: None):
            bm.build("c10", only={"audio", "sfx"})
        names = [c[0].rsplit("/", 1)[-1] for c in calls]
        self.assertEqual(names.count("sfx_areas.py"), 2)
        self.assertEqual(names.count("fanfare_audio.py"), 2)   # the campaign maps run convert_audio through fanfare_audio.py (F-GRUNT-BIRTHDAY)
        self.assertNotIn("convert_campaign.py", names)

    def test_vocals_are_enabled(self):
        for name in MAPS:
            self.assertNotIn(name, aivox.NO_VOCALS_YET)

    def test_the_sound_ram_budget_reserves_the_streams(self):
        import ambient_bank
        import sfx_areas
        for name in MAPS:
            self.assertIn(name, sfx_areas.CAMPAIGN_MAPS)
            self.assertIn(name, ambient_bank.CAMPAIGN_MAPS)

    def test_the_runtime_knows_the_dialogue_maps(self):
        text = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        line = next(l for l in text.splitlines() if l.startswith("int map_has_dialogue"))
        self.assertIn("return map < MAP_COUNT;", line)                        # every campaign map (2026-10-30)
        for name, (map_id, *_rest) in MAPS.items():
            self.assertTrue(1 <= map_id <= 4, name)


class DataTests(unittest.TestCase):
    def test_every_scripted_sound_and_music_loop_is_playable(self):
        import build_map as build_a10   # a10's staging checks (audio_dependencies) live in build_map since 2026-10-27
        for name in MAPS:
            if not built(name):
                continue
            audit = json.loads((ROOT / "assets_build" / name / "campaign" / "runtime_audit.json").read_text(encoding="utf-8"))
            self.assertFalse(audit.get("silent_sound_tags"), name)           # every scripted line has a duration
            with tempfile.TemporaryDirectory() as tmp:
                disc = Path(tmp)
                bm.stage_map(name, disc)
                report = build_a10.audio_dependencies(disc / name, set(audit["sound_tags"]), set(audit["music_tags"]), set())
            self.assertEqual(report["missing_tags"], [], name)

    def test_index_matches_the_paks_and_streams_are_whole_versions(self):
        for name, (_, loops_expected, _, _) in MAPS.items():
            if not built(name):
                continue
            audio = ROOT / "assets_build" / name / "audio"
            manifest = json.loads((audio / "audio_manifest.json").read_text(encoding="utf-8"))
            blob = (audio / "dialogue_index.bin").read_bytes()
            magic, version, rows, loops, entry, loop = struct.unpack_from("<4s5I", blob)
            self.assertEqual((magic, version, entry, loop), (b"DCDL", 4, 32, 24), name)
            sizes = [(audio / f"{n}.bin").stat().st_size for n in build_dialogue.PAKS]
            # a FIREFIGHT host map (b30): tools/assets/discography_pack.py merges the DISCOGRAPHY arena songs in after build_dialogue (loop rows 0xFFF1..0xFFF3,
            # their streams appended to music.bin); the campaign's own index is what is left without them
            ent, lp, alts, mouth = dp.parse_index(blob)
            ours = [e for e in ent if e[0] in dp.OUR_ENTRY_TAGS]
            if ours:
                self.assertIn(name, dp.FIREFIGHT_HOSTS)
                keep = [i for i, l in enumerate(lp) if l[0] not in dp.OUR_LOOP_TAGS]
                blob = dp.emit_index([e for e in ent if e[0] not in dp.OUR_ENTRY_TAGS], [lp[i] for i in keep], [alts[i] for i in keep], mouth)
                loops = len(keep)
                sizes[build_dialogue.PAKS.index("music")] = min(e[1] for e in ours)
            self.assertEqual(loops, loops_expected, name)
            again = build_dialogue.build_index(manifest, dict(zip(build_dialogue.PAKS, sizes)))
            self.assertEqual(again, blob, f"dialogue_index.bin is stale: python tools/assets/build_dialogue.py --audio assets_build/{name}/audio")
            rows_ = [e for e in manifest["entries"] if e["pak"] in ("music", "cutscene")]
            # a one permutation sound (a10_07 "out" 7.6 s, b40 chief_insert_chip 0.7 s) is whole already; a chunk of a chain would sit in a tag of many entries
            per_tag = {}
            for e in rows_:
                per_tag[e["tag"]] = per_tag.get(e["tag"], 0) + 1
            self.assertTrue(all(e.get("stitched") or per_tag[e["tag"]] == 1 for e in rows_), name)
            self.assertLessEqual(max(per_tag.values()), 32, name)             # the runtime selector's bound (dialogue.c)
            classes19 = {e["tag"] for e in manifest["entries"] if e["pak"] == "aivox"}
            self.assertFalse(classes19 & {e["tag"] for e in manifest["entries"] if e["pak"] in ("music", "dialog", "cutscene")}, name)

    def test_staged_audio_fits_the_disc_and_vocals_fit_the_sound_ram(self):
        for name, (_, _, voices, limit) in MAPS.items():
            if not built(name):
                continue
            with tempfile.TemporaryDirectory() as tmp:
                disc = Path(tmp)
                bm.stage_map(name, disc)
                audio = disc / name / "audio"
                self.assertEqual({p.name for p in audio.iterdir()}, {"dialogue_index.bin", "music.bin", "dialog.bin", "cutscene.bin"}, name)
                self.assertLess(sum(p.stat().st_size for p in audio.iterdir()) / 1048576, limit, name)
                self.assertTrue((disc / name / "sfx" / "aivox.bin").exists(), name)
            root = ROOT / "assets_build" / name / "sfx"
            table = aivox.read_dcav((root / "aivox.bin").read_bytes())
            self.assertEqual(len(table["voices"]), voices, name)
            report = json.loads((root / "sfx_areas.json").read_text(encoding="utf-8"))["report"]
            per_bsp, names = {}, {v["name"] for v in table["voices"]}
            for block in report["play_blocks"]:
                if block["name"] in names:
                    for bsp in block["bsps"] or []:
                        per_bsp[bsp] = per_bsp.get(bsp, 0) + block["bytes"]
            self.assertTrue(per_bsp and max(per_bsp.values()) <= aivox.load_plan(None, name)["bank_cap_kb"] * 1024, (name, per_bsp))
            self.assertIn(report["runtime_budget_bytes"], (1728 * 1024, 1728 * 1024 + 0x30000 - 0x21100), name)   # + R2's reclaimed 60 KB once rebaked
            self.assertFalse(report["runtime_over_budget"], name)


if __name__ == "__main__":
    unittest.main()
