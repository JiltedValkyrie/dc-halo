"""Whole-map bake reuse (tools/assets/bake_reuse.py, the user 2026-11-29): `build_map.py --all` / `--mp-all` keep a map whose bake is current.
A fake repo and assets_build in a temp folder; the settings and tool identities are stubbed (they read config.local and run ffmpeg / gcc)."""
import json
import os
import re
import sys
import tempfile
import types
import threading
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import bake_reuse as br   # noqa: E402
import build_map as bm   # noqa: E402

SETTINGS = {"disc_profile": "full", "DCE_SENV_R565": "off"}


def table(name, gen):
    return {"tags": ["tools/assets/" + gen, "--map", name], "bsp": ["tools/assets/shared_bsp.py", "--map", name]}


class Fake(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name) / "repo"
        self.built = Path(self.tmp.name) / "built"
        a = self.root / "tools" / "assets"
        a.mkdir(parents=True)
        (a / "gen_a.py").write_text("import shared_lib\n", encoding="utf-8")
        (a / "gen_b.py").write_text("import subprocess\nsubprocess.run(['python', 'child_b.py'])\n", encoding="utf-8")   # a child script, named only in a string
        (a / "child_b.py").write_text("x = 1\n", encoding="utf-8")
        (a / "shared_lib.py").write_text("y = 2\n", encoding="utf-8")
        (a / "shared_bsp.py").write_text("z = 3\n", encoding="utf-8")
        (a / "build_map.py").write_text("w = 4\n", encoding="utf-8")
        (a / "table.json").write_text("{}", encoding="utf-8")
        (self.root / "assets_editable" / "dce-map-editor" / "maps" / "m1").mkdir(parents=True)
        (self.root / "assets_editable" / "dce-map-editor" / "maps" / "m2").mkdir(parents=True)
        (self.root / "assets_editable" / "dce-map-editor" / "maps" / "m1" / "p.json").write_text("1", encoding="utf-8")
        (self.root / "assets_editable" / "dce-map-editor" / "maps" / "m2" / "p.json").write_text("2", encoding="utf-8")
        self.tables = {"m1": table("m1", "gen_a.py"), "m2": table("m2", "gen_b.py")}
        self.settings = dict(SETTINGS)
        self.patches = [mock.patch.object(br, "settings_part", lambda: dict(self.settings)),
                        mock.patch.object(br, "tools_part", lambda: {"python": "3.12"}),
                        mock.patch.object(br, "external_paths", lambda name, t: {})]
        for p in self.patches:
            p.start()
        br._MEMO.clear()

    def tearDown(self):
        for p in self.patches:
            p.stop()
        self.tmp.cleanup()

    def bake(self, names):
        """A fake bake: each map's folder gets its packs, then the record, as build_batches does after a whole bake."""
        verdicts = br.plan(names, self.tables, {}, self.root, self.built, stale={})
        baked = [n for n in names if not verdicts[n][0]]
        for n in baked:
            d = self.built / n
            d.mkdir(parents=True, exist_ok=True)
            br.invalidate(d)
            (d / "models.pak").write_bytes(b"M" + n.encode())
            (d / "bsp").mkdir(exist_ok=True)
            (d / "bsp" / "a.dcb").write_bytes(b"B" + n.encode())
            (d / "step_stamps.json").write_text("{}", encoding="utf-8")   # bookkeeping: not in the folder digest
            br.write(d, *verdicts[n][2:])
        return baked

    def touch(self, path, text):
        path.write_text(text, encoding="utf-8")
        t = time.time() + 5
        os.utime(path, (t, t))   # a new mtime even on a coarse clock


class Reuse(Fake):
    def test_unchanged_tree_second_bake_skips_every_map(self):
        self.assertEqual(self.bake(["m1", "m2"]), ["m1", "m2"])
        self.assertEqual(self.bake(["m1", "m2"]), [])

    def test_touching_one_generator_rebakes_only_the_maps_that_run_it(self):
        self.bake(["m1", "m2"])
        self.touch(self.root / "tools" / "assets" / "shared_lib.py", "y = 5\n")   # imported by gen_a only
        self.assertEqual(self.bake(["m1", "m2"]), ["m1"])
        self.touch(self.root / "tools" / "assets" / "child_b.py", "x = 9\n")   # run by gen_b as a child process (string literal)
        self.assertEqual(self.bake(["m1", "m2"]), ["m2"])
        self.touch(self.root / "tools" / "assets" / "shared_bsp.py", "z = 7\n")   # a step both maps run
        self.assertEqual(self.bake(["m1", "m2"]), ["m1", "m2"])

    def test_a_reason_names_what_moved(self):
        self.bake(["m1"])
        self.touch(self.root / "tools" / "assets" / "shared_lib.py", "y = 6\n")
        current, why = br.check("m1", self.tables["m1"], {}, self.root, self.built, [])[:2]
        self.assertFalse(current)
        self.assertEqual(why, "sources changed: tools/assets/shared_lib.py")

    def test_setting_and_disc_profile_rebake(self):   # (DCE_TORCH_BUMP is no setting since 2026-12-02: the normal maps always bake)
        self.bake(["m1", "m2"])
        self.settings["DCE_SENV_R565"] = "on"
        self.assertEqual(self.bake(["m1", "m2"]), ["m1", "m2"])
        self.settings["disc_profile"] = "map_mono+voice_rates"   # PLAY_MODE gdrom with cuts
        self.assertEqual(self.bake(["m1", "m2"]), ["m1", "m2"])
        self.assertEqual(self.bake(["m1", "m2"]), [])

    def test_data_change_and_own_editor_folder_only(self):
        self.bake(["m1", "m2"])
        self.touch(self.root / "assets_editable" / "dce-map-editor" / "maps" / "m2" / "p.json", "3")   # m2's own editor folder
        self.assertEqual(self.bake(["m1", "m2"]), ["m2"])
        self.touch(self.root / "tools" / "assets" / "table.json", '{"a": 1}')   # shared data: every map
        self.assertEqual(self.bake(["m1", "m2"]), ["m1", "m2"])

    def test_deleted_or_edited_pack_rebakes(self):
        self.bake(["m1", "m2"])
        (self.built / "m1" / "models.pak").unlink()
        current, why = br.check("m1", self.tables["m1"], {}, self.root, self.built, [])[:2]
        self.assertEqual((current, why), (False, "output missing: models.pak"))
        self.assertEqual(self.bake(["m1", "m2"]), ["m1"])
        self.touch(self.built / "m2" / "bsp" / "a.dcb", "hand edit")
        self.assertEqual(self.bake(["m1", "m2"]), ["m2"])
        (self.built / "m1" / "stray.bin").write_bytes(b"x")   # an extra file: not the folder its bake left
        self.assertEqual(self.bake(["m1", "m2"]), ["m1"])

    def test_bookkeeping_files_do_not_move_the_folder(self):
        self.bake(["m1"])
        (self.built / "m1" / "step_stamps.json").write_text('{"x": 1}', encoding="utf-8")
        (self.built / "m1" / "bake_record.json").write_text('{"x": 1}', encoding="utf-8")
        self.assertEqual(self.bake(["m1"]), [])

    def test_missing_incomplete_or_old_record_rebakes(self):
        self.bake(["m1"])
        rec = self.built / "m1" / br.RECORD
        br.invalidate(self.built / "m1")   # a bake that started and did not finish
        self.assertEqual(json.loads(rec.read_text())["complete"], False)
        self.assertEqual(self.bake(["m1"]), ["m1"])
        data = json.loads(rec.read_text())
        data["version"] = br.VERSION - 1   # a record without today's fields: stale once
        rec.write_text(json.dumps(data))
        self.assertEqual(self.bake(["m1"]), ["m1"])
        rec.unlink()
        self.assertEqual(self.bake(["m1"]), ["m1"])
        self.assertEqual(self.bake(["m1"]), [])

    def test_flags_and_command_change_rebake(self):
        self.bake(["m1"])
        self.assertFalse(br.plan(["m1"], self.tables, {"bake_impostors": True}, self.root, self.built, stale={})["m1"][0])
        self.tables["m1"]["tags"] = self.tables["m1"]["tags"] + ["--vehicle-lod"]
        self.assertEqual(self.bake(["m1"]), ["m1"])

    def test_make_disc_stale_steps_rebake(self):
        self.bake(["m1"])
        current, why = br.check("m1", self.tables["m1"], {}, self.root, self.built, ["models"])[:2]
        self.assertEqual((current, why), (False, "make disc would refuse: stale models"))


class Externals(Fake):
    def test_a_map_that_reads_a_rebaked_map_rebakes_too(self):
        deps = {"m1": {"m2/models.pak": "m2"}, "m2": {}}
        with mock.patch.object(br, "external_paths", lambda name, t: deps[name]):
            self.assertEqual(self.bake(["m1", "m2"]), ["m1", "m2"])
            self.assertEqual(self.bake(["m1", "m2"]), ["m1"])   # m1 was fingerprinted before m2's first pack existed ("missing"): once more, never a wrong reuse
            self.assertEqual(self.bake(["m1", "m2"]), [])
            self.touch(self.root / "tools" / "assets" / "child_b.py", "x = 2\n")   # m2's code only
            v = br.plan(["m1", "m2"], self.tables, {}, self.root, self.built, stale={})
            self.assertEqual((v["m1"][0], v["m1"][1]), (False, "reads m2, rebaked in this run"))
            self.bake(["m1", "m2"])
            self.assertEqual(self.bake(["m1", "m2"]), [])
            self.touch(self.built / "m2" / "models.pak", "outside")   # m2's pack changed by another run: m1 read the old one
            self.assertIn("externals changed: m2/models.pak", br.check("m1", self.tables["m1"], {}, self.root, self.built, [])[1])

    def donor(self, rows):
        """a10 with the buy terminal: tag 0 = the model, naming tag 1 (shader) and tag 2 (bitmap) in its blob; rows = the donor's tagindex."""
        import struct
        import custom_models as cm
        d = self.built / "a10"
        d.mkdir(parents=True, exist_ok=True)
        blob = bytearray(112)
        struct.pack_into("<H", blob, 12, 1)   # one shader
        struct.pack_into("<I", blob, 52, 96)   # at 96: its tag, its base bitmap
        struct.pack_into("<II", blob, 96, 1, 0)
        struct.pack_into("<I", blob, 104, 2)
        self.stamp = getattr(self, "stamp", 0) + 10
        for name, data in (("tagindex.bin", cm.write_tagindex(rows)), ("models.pak", cm.write_models([(0, bytes(blob))]))):
            (d / name).write_bytes(data)
            os.utime(d / name, (time.time() + self.stamp, time.time() + self.stamp))   # a new mtime even on a coarse clock

    def test_a_donor_tagindex_counts_by_the_rows_the_terminal_copies(self):
        """a10's profile bake (after --all) appends rows to a10/tagindex.bin (skull model, fanfare): the FIREFIGHT maps' records must stay current.
        Only a change to the terminal's own rows (model, shader, bitmap: id, class, name, flags) moves them."""
        import ff_terminal_model as ff
        rows = [(ff.MODE, ff.MODEL, 1), (b"2dhs", "levels\\a10\\shaders\\tech", 1), (ff.BITM, "levels\\a10\\bitmaps\\tech rack plate", 1), (ff.BITM, "levels\\a10\\bitmaps\\other", 1)]
        steps = {"ff-terminal": ["tools/assets/ff_terminal_model.py", "--map", "m1"]}

        def externals(table=steps):
            return br.externals_part("m1", table, br.Hasher(), self.built)

        with mock.patch.object(br, "external_paths", lambda name, t: {"a10/tagindex.bin": "a10", "a10/models.pak": "a10"}):
            self.donor(rows)
            before = externals()
            self.assertTrue(before["a10/tagindex.bin"].startswith("rows:"), before)
            self.assertEqual(len(before["a10/models.pak"]), 40)   # the pack stays a whole-file sha1
            self.donor(rows + [(ff.MODE, "skull", 1)])   # appended after the terminal's rows
            self.assertEqual(externals(), before)
            self.donor([*rows[:3], (ff.BITM, "levels\\a10\\bitmaps\\a longer unrelated name", 1)])   # a row the terminal does not name
            self.assertEqual(externals(), before)
            self.donor([*rows[:2], (ff.BITM, "levels\\a10\\bitmaps\\renamed", 1), rows[3]])   # a row it copies
            self.assertNotEqual(externals()["a10/tagindex.bin"], before["a10/tagindex.bin"])
            self.donor([*rows[:2], (ff.BITM, rows[2][1], 3), rows[3]])   # its flags
            self.assertNotEqual(externals()["a10/tagindex.bin"], before["a10/tagindex.bin"])
            self.donor(rows[1:])   # no terminal model in the donor
            self.assertEqual(externals()["a10/tagindex.bin"], "missing")
            (self.built / "a10" / "tagindex.bin").unlink()
            self.assertEqual(externals()["a10/tagindex.bin"], "missing")
            self.donor(rows)
            self.assertEqual(externals({"tags": ["tools/assets/gen_a.py"]})["a10/tagindex.bin"], br._sha1(self.built / "a10" / "tagindex.bin"))   # not an ff-terminal map: the whole file

    def test_audited_external_reads_of_the_real_tables(self):
        stop = self.patches[2]
        stop.stop()
        try:
            import mp_maps
            for name in [*bm.BUILDABLE, *mp_maps.MP_MAPS]:
                ext = br.external_paths(name, bm.steps(name))
                self.assertNotIn(name, ext.values(), name)
                if "skull-model" in bm.steps(name):
                    self.assertEqual(ext.get("bloodgulch/tags.pak"), "bloodgulch", name)
                if "ff-terminal" in bm.steps(name):
                    self.assertTrue({"a10/models.pak", "d40/models.pak"} & set(ext), name)
            for h2, host in mp_maps.MP_H2_HOSTED.items():
                self.assertIn(f"h2/{h2}", br.external_paths(host, bm.steps(host)))
        finally:
            stop.start()

    def test_scripts_that_name_assets_build_are_the_audited_ones(self):
        """Every step script (campaign and MULTIPLAYER tables) that names assets_build, reviewed 2026-11-29 for reads outside its own map folder.
        Only ff_terminal_model (DONORS), skull_model (SOURCE_MAP's tags.pak), h2_ambience (CE_LOOPS, assets_build/h2) and mp_nav_bake
        (assets_build/h2) do, and bake_reuse.external_paths lists them; the rest read and write assets_build/<own map> (export_vehicles_h2: the
        host's own vehicles.bin; sfx_areas, stitch_music, build_dialogue, build_cinematics: assets_build/audio for a10 only). A new script here:
        review it for external_paths, then add it."""
        import mp_maps
        reviewed = {
            "aivox.py", "ambient_bank.py", "apply_preferred_models.py", "bake_impostors.py", "build_cinematics.py", "build_credits_art.py",
            "build_dialogue.py", "convert_anims.py", "convert_bitmaps.py", "convert_bsp.py", "convert_campaign.py", "convert_collision.py",
            "convert_door_collision.py", "convert_models.py", "convert_object_collision.py", "convert_placements.py", "convert_subtitles.py", "convert_vehicle_collision.py",
            "cut_bsp_chunks.py", "cutscene_cards.py", "dco_touch.py", "decals.py", "discography_pack.py", "export_attachments.py",
            "export_chunk_vis.py", "export_credits_audio.py", "export_dynamic_lights.py", "export_footsteps.py", "export_hud_sprites.py", "export_map_info.py",
            "export_matfx.py", "export_object_lights.py", "export_planar_fog.py", "export_tags.py", "export_vehfx.py", "export_vehicles.py",
            "export_vehicles_h2.py", "export_water.py", "export_weapons.py", "fanfare_audio.py", "ff_terminal_model.py", "h2_ambience.py",
            "h2snd.py", "inspect_campaign.py", "mp_audio.py", "mp_deathvox.py", "mp_models.py", "mp_nav_bake.py",
            "mp_weapons.py", "recorded_paths.py", "sfx_areas.py", "sfx_use.py", "skull_model.py", "stitch_music.py",
            "vehicle_audio.py", "weapon_audio.py", "xfar.py",
        }
        scripts = {Path(c[0]).name for n in [*bm.BUILDABLE, *mp_maps.MP_MAPS] for c in bm.steps(n).values() if str(c[0]).endswith(".py")}
        named = set()
        for s in sorted(scripts):
            for d in ("tools/assets", "tools/audio"):
                p = ROOT / d / s
                if p.is_file() and re.search(r'assets_build|\bB\s*=\s*ROOT', p.read_text(encoding="utf-8", errors="replace")):
                    named.add(s)
        self.assertEqual(sorted(named - reviewed), [])


class Inputs(Fake):
    """Parity 2026-11-29: what the fingerprint was missing (Pillow, src/ text and fonts, CORTANA2, the probe headers)."""

    def test_pillow_is_a_tool_of_the_fingerprint(self):
        br._tools_identity.cache_clear()
        try:
            with mock.patch.object(br.step_stamps, "tool_identity", lambda t: "stub"), \
                    mock.patch.object(br, "_version", lambda dist: f"{dist}-9"):
                ident = dict(br._tools_identity())
        finally:
            br._tools_identity.cache_clear()
        self.assertEqual(ident["Pillow"], "Pillow-9")
        self.assertEqual(ident["numpy"], "numpy-9")

    def test_text_is_not_map_data(self):   # Lead 2026-12-03, her "Why does text rebake maps?": a changed row, tag text, widget header or font moves NO map
        for rel in ("src/lang_ja.json", "src/lang_en.json", "src/lang_ru.json", "src/tag_text_en.json", "src/menu_widgets.h", "third_party/exo2/a.ttf",
                    "third_party/ibm-plex-sans-jp/IBMPlexSansJP-Medium-subset.ttf"):
            (self.root / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.root / rel).write_text("v1", encoding="utf-8")
        data = br.data_files("m1", br.Hasher(), self.root)
        for rel in data:
            self.assertFalse(rel.startswith("src/lang_") or rel in ("src/tag_text_en.json", "src/menu_widgets.h") or rel.endswith(".ttf"), rel)
        self.assertEqual(br.text_part("m1", self.tables["m1"], br.Hasher(), self.root), {})   # no 'subtitles' step: nothing of the text
        self.bake(["m1", "m2"])
        for rel in ("src/lang_en.json", "src/lang_ja.json", "src/lang_ru.json", "src/tag_text_en.json", "src/menu_widgets.h", "third_party/exo2/a.ttf",
                    "third_party/ibm-plex-sans-jp/IBMPlexSansJP-Medium-subset.ttf"):
            self.touch(self.root / rel, "v2")
            self.assertEqual(self.bake(["m1", "m2"]), [], rel)   # every map is still current

    def test_only_the_japanese_subtitle_output_reads_text(self):   # the 'subtitles' step's ja blob and glyph file: ids in the charset of lang_ja.json, the map's H / T ja text, the glyph font
        ja = self.root / "assets_editable" / "subtitles" / "ja"
        ja.mkdir(parents=True)
        (ja / "m1.json").write_text("[]", encoding="utf-8")
        (self.root / "src").mkdir(exist_ok=True)
        (self.root / "src" / "lang_ja.json").write_text("あい", encoding="utf-8")
        ttf = self.root / "third_party" / "ibm-plex-sans-jp" / "IBMPlexSansJP-Medium-subset.ttf"
        ttf.parent.mkdir(parents=True, exist_ok=True)
        ttf.write_text("t1", encoding="utf-8")
        level = ["あ"]
        root = self.root
        sb = types.ModuleType("subtitle_blob")
        sb._ja_charset = lambda: list((root / "src" / "lang_ja.json").read_text(encoding="utf-8"))
        ls = types.ModuleType("lang_strings")
        ls.ja_level_text = lambda name: list(level)
        self.tables["m1"]["subtitles"] = ["tools/assets/gen_a.py", "--map", "m1"]
        with mock.patch.dict(sys.modules, {"subtitle_blob": sb, "lang_strings": ls}):
            self.assertEqual(sorted(br.text_part("m1", self.tables["m1"], br.Hasher(), root)), ["charset", "level", "third_party/ibm-plex-sans-jp/IBMPlexSansJP-Medium-subset.ttf"])
            self.assertEqual(br.text_part("m2", self.tables["m2"], br.Hasher(), root), {})
            self.bake(["m1", "m2"])
            self.touch(root / "src" / "lang_en.json", "a new menu row")   # not read by the step
            self.touch(root / "src" / "lang_ru.json", "russian")
            self.assertEqual(self.bake(["m1", "m2"]), [])
            self.touch(root / "src" / "lang_ja.json", "あいう")   # a new Japanese character: the glyph ids move, this map only
            self.assertEqual(self.bake(["m1", "m2"]), ["m1"])
            level.append("い")   # this map's H / T text
            self.assertEqual(self.bake(["m1", "m2"]), ["m1"])
            self.touch(ttf, "t2")
            self.assertEqual(self.bake(["m1", "m2"]), ["m1"])
            self.assertEqual(self.bake(["m1", "m2"]), [])

    def test_cortana2_switch_is_a_setting(self):
        (self.root / "src").mkdir(exist_ok=True)
        level = self.root / "src" / "level.c"
        self.assertEqual(br.cortana2(self.root), "none")
        level.write_text("int a;\n#define CORTANA2 1\n", encoding="utf-8")
        self.assertEqual(br.cortana2(self.root), "1")
        level.write_text("int a;\n#define CORTANA2 0\n", encoding="utf-8")
        self.assertEqual(br.cortana2(self.root), "0")
        self.patches[0].stop()
        try:
            import disc_profile
            with mock.patch.object(br, "ROOT", self.root), mock.patch.object(disc_profile, "signature", lambda: "full"), \
                    mock.patch.object(br, "h2_maps_identity", lambda: "h2"), mock.patch.object(br.step_stamps, "setting", lambda k: ""):
                self.assertEqual(br.settings_part()["CORTANA2"], "0")   # flipping it moves every map's stamp (b40 / c40 / d40 bake for it)
        finally:
            self.patches[0].start()

    def test_probe_c_include_closure_is_data(self):
        src = self.root / "src"
        src.mkdir(exist_ok=True)
        (src / "vehicle.c").write_text('#include "vehicle.h"\n#include <stdio.h>\n', encoding="utf-8")
        (src / "vehicle.h").write_text('#include "deep.h"\n#include "absent.h"\n', encoding="utf-8")
        (src / "deep.h").write_text("int d;\n", encoding="utf-8")
        self.assertEqual(br.include_closure(br.PROBE_C, self.root), ["src/deep.h", "src/vehicle.c", "src/vehicle.h"])
        self.tables["m1"] = dict(self.tables["m1"], cinematics=["tools/assets/shared_bsp.py", "--map", "m1"])   # m1 runs a probe step, m2 does not
        self.assertIn("src/deep.h", br.data_files("m1", br.Hasher(), self.root, self.tables["m1"]))
        self.assertNotIn("src/deep.h", br.data_files("m2", br.Hasher(), self.root, self.tables["m2"]))
        self.bake(["m1", "m2"])
        self.touch(src / "deep.h", "int e;\n")   # a header the probe DLL compiles in, two levels down
        self.assertEqual(self.bake(["m1", "m2"]), ["m1"])   # only the map that runs the probe


class BuildBatches(Fake):
    """build_batches with the bake faked: events name what ran, in order (thread-safe appends)."""

    def setUp(self):
        super().setUp()
        self.events = []
        self.fail = {}
        self.barrier = None
        self.tables["mp1"] = table("mp1", "gen_a.py")
        self.tables["bloodgulch"] = table("bloodgulch", "gen_b.py")
        self.tables["m1"]["skull-model"] = ["tools/assets/shared_bsp.py", "--map", "m1"]
        import mp_maps
        import skull_model
        real_plan = br.plan
        self.assertEqual(skull_model.SOURCE_MAP, "bloodgulch")
        more = [mock.patch.object(bm, "steps", lambda n: self.tables[n]),
                mock.patch.object(bm, "build", self.fake_build),
                mock.patch.object(bm, "run_phase", self.one_phase),
                mock.patch.object(bm, "B", self.built), mock.patch.object(br, "ROOT", self.root), mock.patch.object(br, "B", self.built),
                mock.patch.object(br, "plan", lambda names, tables, flags, force=(): real_plan(names, tables, flags, stale={}, force=force)),
                mock.patch.object(mp_maps, "MP_MAPS", {"mp1": 3, "bloodgulch": 3}),
                mock.patch.object(mp_maps, "MP_H2_HOSTED", {}),
                mock.patch.dict(os.environ)]
        for p in more:
            p.start()
        self.patches += more
        br._INVALID.clear()

    def fake_build(self, name, only=None, skip_audio=False, rebake_impostors=False, phase=None, skip=()):
        self.events.append(("build", name, tuple(sorted(only or ())), phase))
        if self.barrier is not None:
            self.barrier.wait(timeout=10)
        d = self.built / name
        d.mkdir(parents=True, exist_ok=True)
        br.invalidate(d)
        if name in self.fail:
            raise self.fail[name]
        if name == "bloodgulch":   # its tags.pak differs every bake (what skull_model reads)
            self.tags = getattr(self, "tags", 0) + 1
            (d / "tags.pak").write_bytes(b"tags %d" % self.tags)
        (d / "models.pak").write_bytes(b"pak " + name.encode() + " ".join(sorted(only or ())).encode())

    def one_phase(self, names, phase, *args):
        if phase != bm.PHASES[0]:
            return []
        self.events.append(("phase", tuple(names)))
        for n in names:
            self.fake_build(n, None, False, False, phase)
        return []

    def baked(self):
        out = sorted({e[1] for e in self.events if e[0] == "build"})
        self.events.clear()
        return out

    def test_second_all_bakes_nothing_and_rebake_all_bakes_everything(self):
        bm.build_batches(["m1", "m2"], reuse=True)
        self.assertEqual(self.baked(), ["m1", "m2"])
        bm.build_batches(["m1", "m2"], reuse=True)
        self.assertEqual(self.baked(), [])
        bm.build_batches(["m1", "m2"], reuse=True, rebake_all=True)
        self.assertEqual(self.baked(), ["m1", "m2"])
        bm.build_batches(["m1", "m2"], only={"tags"}, reuse=True)   # --only: no reuse, and its builds leave the records incomplete
        self.assertEqual(self.baked(), ["m1", "m2"])
        bm.build_batches(["m1", "m2"], reuse=True)
        self.assertEqual(self.baked(), ["m1", "m2"])
        bm.build_batches(["m1", "m2"], reuse=False)   # no reuse at all
        self.assertEqual(self.baked(), ["m1", "m2"])

    def test_named_maps_are_always_baked(self):   # --maps / --map with --mp-all: what is named is baked, the rest may be reused
        bm.build_batches(["m1", "m2"], reuse=True)
        self.baked()
        bm.build_batches(["m1", "m2"], reuse=True, force=["m1"])
        self.assertEqual(self.baked(), ["m1"])

    def test_content_both_one_campaign_map_left_keeps_phases_and_runs_before_the_mp_pool(self):
        names = ["m1", "m2", "mp1"]
        bm.build_batches(names, reuse=True)
        self.events.clear()
        self.touch(self.root / "tools" / "assets" / "shared_lib.py", "y = 8\n")   # gen_a: m1 and mp1 only
        bm.build_batches(names, reuse=True)
        self.assertEqual(self.events[0], ("phase", ("m1",)))   # the REQUESTED names had two campaign maps: phases, never one pool with mp1
        builds = [e[1] for e in self.events if e[0] == "build"]
        self.assertEqual(builds, ["m1", "mp1"])                # m1 whole before mp1 starts (zanzibar reads b30's loops.bin)
        self.assertIsNone(self.events[-1][3])                  # mp1 in the pool (no phase)

    def test_one_campaign_map_finishes_before_the_mp_jobs(self):
        seen, real = {}, self.fake_build

        def slow(name, *args):
            if name == "m2":
                time.sleep(0.3)   # a slow campaign bake: in one shared pool mp1 would start meanwhile
            else:
                seen[name] = (self.built / "m2" / "models.pak").is_file()
            real(name, *args)
        with mock.patch.object(bm, "build", slow), mock.patch.object(__import__("bake_limits"), "plan", lambda jobs, *a, **k: (2,)):
            bm.build_batches(["m2", "mp1"], reuse=False)
        self.assertEqual(seen, {"mp1": True})   # m2 had finished when mp1 started

    def test_two_jobs_of_one_map_at_once_mark_the_record_once_on_the_main_thread(self):
        import mp_maps
        self.tables["mp1"].update({"netgame-x": ["tools/assets/shared_bsp.py"], "mp-nav-x": ["tools/assets/shared_bsp.py"]})
        bm.build_batches(["mp1"], reuse=True)
        rec = self.built / "mp1" / br.RECORD
        self.assertTrue(json.loads(rec.read_text())["complete"])
        self.events.clear()
        self.touch(self.root / "tools" / "assets" / "shared_lib.py", "y = 9\n")
        real_invalidate, real_replace, calls, replaced = br.invalidate, os.replace, [], []

        def watched(d):
            calls.append(threading.current_thread() is threading.main_thread())
            real_invalidate(d)

        def counted(src, dst):
            if Path(dst).name == br.RECORD:
                replaced.append(json.loads(Path(src).read_text(encoding="utf-8"))["complete"])
            real_replace(src, dst)
        self.barrier = threading.Barrier(2)   # the host job and the arena job reach invalidate together
        with mock.patch.object(mp_maps, "MP_H2_HOSTED", {"x": "mp1"}), mock.patch.object(br, "invalidate", watched), \
                mock.patch.object(br.os, "replace", counted), mock.patch.object(__import__("bake_limits"), "plan", lambda jobs, *a, **k: (2,)):
            bm.build_batches(["mp1"], reuse=True)
        self.assertEqual(len([e for e in self.events if e[0] == "build"]), 2)   # two jobs of one map ran
        self.assertTrue(calls[0])                     # marked on the main thread before any job
        self.assertEqual(len(calls), 3)               # then each job's own call ...
        self.assertEqual(replaced, [False, True])     # ... a no-op: the record is marked once, then written once
        self.assertTrue(json.loads(rec.read_text())["complete"])
        self.assertFalse((self.built / "mp1" / (br.RECORD + ".tmp")).exists())

    def test_skull_model_runs_again_after_bloodgulch_and_is_recorded_from_it(self):
        deps = {"m1": {"bloodgulch/tags.pak": "bloodgulch"}}
        names = ["m1", "m2", "bloodgulch"]
        with mock.patch.object(br, "external_paths", lambda name, t: deps.get(name, {})):
            bm.build_batches(names, reuse=True)
            builds = [(e[1], e[2]) for e in self.events if e[0] == "build"]
            self.assertEqual(builds[-1], ("m1", ("skull-model",)))   # after the MULTIPLAYER pool, in the same run
            self.assertLess(builds.index(("bloodgulch", ())), len(builds) - 1)
            self.events.clear()
            bm.build_batches(names, reuse=True)
            self.assertEqual(self.baked(), [])   # m1's record names THIS run's tags.pak (taken again after the rerun), not the one before it

    def test_a_failed_bloodgulch_leaves_the_skull_readers_unrecorded(self):
        self.fail["bloodgulch"] = SystemExit("bloodgulch step failed")
        with self.assertRaises(SystemExit):
            bm.build_batches(["m1", "m2", "bloodgulch"], reuse=True)
        self.assertNotIn(("build", "m1", ("skull-model",), None), self.events)
        self.assertTrue(br.read(self.built / "m2").get("complete"))       # not a skull reader: recorded
        self.assertFalse(br.read(self.built / "m1").get("complete"))      # read the old bloodgulch: baked again next run
        self.assertFalse(br.read(self.built / "bloodgulch").get("complete"))

    def test_a_job_system_exit_never_skips_the_other_jobs_or_the_records(self):
        self.fail["mp1"] = SystemExit("a step's SystemExit")
        with self.assertRaises(SystemExit):
            bm.build_batches(["m2", "mp1", "bloodgulch"], reuse=True)
        self.assertTrue(br.read(self.built / "bloodgulch").get("complete"))   # the other job finished and was recorded
        self.assertTrue(br.read(self.built / "m2").get("complete"))
        self.assertFalse(br.read(self.built / "mp1").get("complete"))


class RunPhase(unittest.TestCase):
    def test_a_system_exit_in_one_map_lets_the_others_finish_the_phase(self):
        ran = []

        def build(name, *args):
            ran.append(name)
            if name == "a":
                raise SystemExit("step a failed")
        with mock.patch.object(bm, "build", build), mock.patch.dict(os.environ):
            failed = bm.run_phase(["a", "b"], "P0", 2, {})
            self.assertEqual(sorted(ran), ["a", "b"])
            self.assertEqual([f[0] for f in failed], ["a"])
            ran.clear()
            failed = bm.run_phase(["a", "b"], "P4", 2, {})
            self.assertEqual(ran, ["a", "b"])
            self.assertEqual([f[0] for f in failed], ["a"])


class Command(unittest.TestCase):
    def test_rebake_all_flag_and_build_game_switch(self):
        source = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn('parser.add_argument("--rebake-all"', source)
        self.assertIn("reuse=args.all or args.mp_all, rebake_all=args.rebake_all", source)
        self.assertIn("force=named", source)   # --map / --maps: what is named is always baked (BUILD.md)
        ps1 = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        self.assertIn("[switch]$RebakeAll", ps1)
        self.assertEqual(ps1.count('@(if ($RebakeAll) { "--rebake-all" })'), 2)   # the campaign / both bake and the MULTIPLAYER bake

    def test_make_disc_gate_unchanged(self):
        vbi = (ROOT / "tools" / "verify_build_inputs.py").read_text(encoding="utf-8")
        # make disc's verify_build_inputs stays the authority and never TRUSTS the reuse record: no check is skipped because a record says current. PF-3 (Parity's 4.1a audit, Lead 2026-12-03)
        # lets it READ the record to refuse more: the name appears only in the reuse gate (reuse_verdicts / reuse_problems), the usage text and the docstring, and the gate only ever adds a failure.
        start = vbi.index("def reuse_maps(")
        end = vbi.index("def parse(argv):")
        outside = vbi[:start] + vbi[end:]
        self.assertEqual([l.strip() for l in outside.splitlines() if "bake_reuse" in l and not l.lstrip().startswith(("#", "9. Bake reuse", "files read", "verify_build_inputs.py --reuse-status"))
                          and "reuse_problems" not in l and "--reuse-status" not in l], [])
        self.assertIn("(lines, []) if release else ([], lines)", vbi[start:end])   # refuse or warn, never a reason to skip a check


if __name__ == "__main__":
    unittest.main()
