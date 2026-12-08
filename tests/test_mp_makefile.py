"""MULTIPLAYER ELF build rules (mk/mp.mk, F15; docs/archive/multiplayer/MP_PORT_PLAN.md section 13): `make -n` only, nothing is compiled.

  - the campaign targets (disc, all) print the same commands with and without mk/mp.mk: the fragment changes no campaign build;
  - mp-elf builds every campaign object again in build/mp/ with the campaign's command line plus -DDCE_MULTIPLAYER=1 (same -O2 / -Os lists, same per-object
    flags; SERIAL_VERBOSE 1: the MP image is a PARITYTEST image);
  - mp-disc makes a -PARITYTEST image from disc 3 with the MP ELF, and the Makefile's only change is its last line.
Needs GNU make (MSYS2 C:/msys64/usr/bin/make.exe or make on PATH); skips without it."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import atexit
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INCLUDE = "-include mk/mp.mk"
MP_ONLY = ("build/mp/mp_net_vehicles.o", "build/mp/net_kos.o", "build/mp/menu_net.o", "build/mp/mp_data_kos.o", "build/mp/net_manifest_io.o", "build/mp/pubaddr.o")   # mk/mp.mk MP_ONLY_OBJS


def find_make():
    for cand in (os.environ.get("MAKE_EXE"), shutil.which("make"), "C:/msys64/usr/bin/make.exe"):
        if cand and Path(cand).is_file():
            return cand
    return None


MAKE = find_make()


_EMPTY_DISC = None


def empty_disc_assets():
    """A campaign-only DISC_ASSETS: an empty folder inside the repo (make gets a relative path), made once, removed when the tests end.
    mk/mp.mk adds the MP ELF to `disc` when DISC_ASSETS/*/mpgame.bin exist (F15.exec), so with the real assets_build/disc the pins would follow
    what the last stage_discs --add-mp left there (2026-11-06: 542 lines vs 288), not the Makefiles."""
    global _EMPTY_DISC
    if _EMPTY_DISC is None:
        (ROOT / "build").mkdir(exist_ok=True)
        _EMPTY_DISC = tempfile.TemporaryDirectory(prefix="mp_makefile_disc_", dir=ROOT / "build")
        atexit.register(_EMPTY_DISC.cleanup)
    return Path(_EMPTY_DISC.name).relative_to(ROOT).as_posix()


# KOS sources that mk/mp.mk names as prerequisites (its build/mp/kos_*.c rules copy and patch them). A dry run needs them to EXIST, not their text.
KOS_SOURCES = ("kernel/net/net_tcp.c", "kernel/arch/dreamcast/hardware/cdrom.c")
_KOS_STUB = None


def kos_stub():
    """KOS_BASE for the dry runs when the environment names none: empty files at KOS_SOURCES in a folder inside the repo, made once, removed when the
    tests end. KallistiOS is git-ignored and built by the launcher, so a fresh clone has no KOS to name (2026-11-05 the MP rules began to name
    net_tcp.c: a dry run then stopped at 'No rule to make target /nokos/...'). Relative path to ROOT, as empty_disc_assets gives it."""
    global _KOS_STUB
    if _KOS_STUB is None:
        (ROOT / "build").mkdir(exist_ok=True)
        _KOS_STUB = tempfile.TemporaryDirectory(prefix="mp_makefile_kos_", dir=ROOT / "build")
        atexit.register(_KOS_STUB.cleanup)
        for rel in KOS_SOURCES:
            (Path(_KOS_STUB.name) / rel).parent.mkdir(parents=True, exist_ok=True)
            (Path(_KOS_STUB.name) / rel).write_bytes(b"")
    return Path(_KOS_STUB.name).relative_to(ROOT).as_posix()


def dry(target, makefile=None, *args):
    # make's own folder (MSYS2 usr/bin) after PATH: its $(shell sed ...) lines (config.local values, BUILD_NUMBER) need sed; a caller's PATH without it warned and went on blank
    path = os.pathsep.join(p for p in (os.environ.get("PATH", ""), str(Path(MAKE).parent)) if p)
    env = dict(os.environ, PATH=path, KOS_BASE=os.environ.get("KOS_BASE") or kos_stub(), HALO2_XISO=os.environ.get("HALO2_XISO", "/noxiso"))
    if not any(str(a).startswith("DISC_ASSETS=") for a in args):   # a caller's own DISC_ASSETS wins
        args = ("DISC_ASSETS=" + empty_disc_assets(),) + tuple(args)
    # SH4ZAM_LIB: any existing file, so a checkout without third_party/SH4DER-PVR/third_party/sh4zam still dry-runs (the same in every run compared)
    # Name/stamp helpers must use this test interpreter, even when `python` is
    # absent or a build shell exports an interpreter for another platform.
    cmd = [MAKE, "-n", "-B", f"PYTHON={Path(sys.executable).as_posix()}", "SH4ZAM_LIB=tools/sh4zam_lib.mk", "PROFILE_BAKED=1"] + (["-f", str(makefile)] if makefile else []) + list(args) + [target]
    r = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, timeout=300,
                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    if r.returncode:
        raise AssertionError(f"{' '.join(cmd)} failed: {r.stderr[-2000:]}")
    return r.stdout


def compiles(text):
    out = {}
    for line in text.splitlines():
        m = re.search(r" -o (\S+\.o)$", line.rstrip())
        if line.startswith("kos-cc") and " -c " in line and m:
            out[m.group(1)] = line.rstrip()
    return out


@unittest.skipUnless(MAKE, "GNU make not found")
class MpMakefile(unittest.TestCase):
    def test_native_option_keeps_dc_backend_and_is_explicit(self):
        default = dry("mp-elf")
        self.assertNotIn("opence_lobby.o", default)
        self.assertNotIn("-DDCE_OPENCE=1", default)
        enabled = dry("mp-elf", None, "MP_OPENCE=1")
        built = compiles(enabled)
        for name in ("menu", "menu_draw", "main", "menu_net", "mp_data_kos", "net_manifest_io",
                     "opence_session", "opence_transport", "opence_content", "opence_content_kos", "opence_lobby"):
            self.assertIn("-DDCE_OPENCE=1", built["build/mp/" + name + ".o"])
        links = [line for line in enabled.splitlines() if line.startswith("kos-cc") and " -c " not in line]
        self.assertEqual(len(links), 1)
        self.assertEqual(links[0].split().count("build/mp/net_manifest_io.o"), 1)
        for name in ("net_kos", "menu_net", "opence_lobby", "opence_content_kos", "opence_transport"):
            self.assertIn("build/mp/" + name + ".o", links[0])
        self.assertIn("opence_stamp.txt", enabled)

    def test_console_setup_in_the_stamp(self):   # it changes menu.h's MP_HUB_* enum and campaign.c: a flip must rebuild every MP object
        mp = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")
        self.assertIn('@echo "$(MP_OPENCE) $(MP_OPENCE_WORLD_PROBE) $(MP_CHUPATHINGY) $(DIRECTORY_CONSOLE_SETUP)$(if $(filter 1,$(XP_VEHICLES)), vehicles)'
                      '$(if $(filter 1,$(XP_AUTOJOIN)), autojoin)$(if $(filter-out 0,$(XP_QA_AUTOPILOT)), autopilot$(XP_QA_AUTOPILOT))" > $@.tmp', mp)   # crossplay F: the XP switches rebuild too
        self.assertIn("$(MP_OBJS) $(MP_ONLY_OBJS): $(MP_OPENCE_STAMP)", mp)

    def test_every_verbose_object_on_the_serial_stamp(self):   # an object compiled with -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE) must rebuild when the tier flips
        mp = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")
        self.assertIn("$(filter build/mp/crossplay_%.o build/mp/xp_route_kos.o,$(MP_ONLY_OBJS)): $(MP_SERIAL_STAMP)", mp)
        # D1 / D4 / XPADVERT: the opence objects carry the tier too (XPLEAVE, XPEPOCH, XPSTART, XPADVERT rows), and rebuild when it flips
        self.assertIn("$(filter build/mp/opence_%.o,$(MP_ONLY_OBJS)): $(MP_SERIAL_STAMP)", mp)
        recipe = mp.split("build/mp/opence_%.o: src/net/opence_%.c $(SHADERS_STAMP)")[1].split("build/mp/")[0]
        self.assertIn("-DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE)", recipe)

        self.assertLess(mp.index("MP_ONLY_OBJS += build/mp/crossplay_catalog.o"), mp.index("$(filter build/mp/crossplay_%.o"))   # the list is whole when the rule is read
        rules = [l for l in mp.splitlines() if l.startswith("build/mp/") and ":" in l and "%" in l.split(":")[0]]
        self.assertIn("build/mp/crossplay_%.o: src/net/crossplay_%.c $(SHADERS_STAMP)", rules)

    def test_makefile_only_change_is_the_last_line(self):
        lines = [l for l in (ROOT / "Makefile").read_text(encoding="utf-8").splitlines() if l.strip()]
        self.assertEqual(lines[-1], INCLUDE)
        self.assertEqual(lines.count(INCLUDE), 1)

    def test_campaign_targets_unchanged(self):
        text = (ROOT / "Makefile").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as tmp:
            bare = Path(tmp) / "Makefile.nomp"
            bare.write_text("\n".join(l for l in text.splitlines() if l != INCLUDE) + "\n", encoding="utf-8", newline="\n")
            for target in ("disc", "all", "clean"):
                with self.subTest(target=target):
                    self.assertEqual(dry(target), dry(target, bare))

    def test_mp_objects_are_the_campaign_lines_plus_the_flag(self):
        camp, mp = compiles(dry("all")), compiles(dry("mp-elf"))
        for dev_only in ("sh4der_frame", "sh4der_glow", "sh4der_shafts", "sh4der_lens", "pvr_fx"):   # #303: PARITYTEST campaign image only (PVR_FX), never the MP ELF
            camp.pop("build/" + dev_only + ".o", None)
        self.assertGreater(len(camp), 50)
        for obj in MP_ONLY:   # the network link: MP ELF only, no campaign counterpart (F-NET-TRANSPORT)
            self.assertIn(" -DDCE_MULTIPLAYER=1 ", mp.pop(obj), obj)
            self.assertNotIn(obj.replace("build/mp/", "build/", 1), camp, obj)
        directory_objects=[obj for obj in mp if obj.startswith(('build/mp/directory_','build/mp/directory-tls/'))]
        self.assertTrue(directory_objects)
        for name in ('runtime','publish','dce','sign','fetch','http','seed','crypto','request','response','listing'):
            obj='build/mp/directory_'+name+'.o'
            self.assertIn(obj,directory_objects)
            self.assertIn(' -DDCE_MULTIPLAYER=1 ',mp[obj])
        for obj in directory_objects:
            line=mp.pop(obj)
            self.assertIn(' -Os ',line)
            self.assertNotIn('-ffast-math',line) # protocol/crypto has no game math flags
            self.assertNotIn(obj.replace('build/mp/','build/',1),camp)
        self.assertIn(" -O2 ",mp.pop("build/mp/kos_cdrom.o")) # F-MP-DMA-STUCK: patched KOS GD-ROM, its own flags, MP only
        self.assertIn(" -O2 ",mp.pop("build/mp/kos_net_tcp.o")) # F-MP-CONSOLE-FIN: patched KOS TCP, its own flags, MP only
        self.assertEqual(sorted(o.replace("build/", "build/mp/", 1) for o in camp), sorted(mp))
        for obj, line in camp.items():
            mobj = obj.replace("build/", "build/mp/", 1)
            got = mp[mobj]
            self.assertIn(" -DDCE_MULTIPLAYER=1 ", got, mobj)
            want = line.replace(" -o " + obj, " -o " + mobj).replace("-DSERIAL_VERBOSE=0", "-DSERIAL_VERBOSE=1").replace("-DMP_EXEC_FORCE_SWAP=0", "-DMP_EXEC_FORCE_SWAP=1").replace("-DPERCEPTION_ON=1", "-DPERCEPTION_ON=0").replace(" -include build/version_stamp.h", " -include build/mp/version_stamp.h")   # the MP ELF's own stamp (same number and hash)   # mk/mp.mk pins MP PERCEPTION_ON 0 by design (enemy hearing: campaign only, 2026-11-05)
            if obj == "build/level.o":   # F-OCEAN (mp.mk EXTRA_CFLAGS): the MP level.o takes OCEAN_SCENE 0 and OCEAN_GALLERY 1 ahead of SERIAL_VERBOSE (the campaign line has no OCEAN_SCENE, its default 0 in ocean_water.h; OCEAN_GALLERY after PERCEPTION_ON); the campaign line has a double space before -DPERCEPTION_ON (make's += join), the MP line one
                want = re.sub(r"-DSERIAL_VERBOSE=1 -DCINE_SHAKE_OFF=0\s+-DPERCEPTION_ON=0 -DOCEAN_GALLERY=1", "-DOCEAN_SCENE=0 -DOCEAN_GALLERY=1 -DSERIAL_VERBOSE=1 -DCINE_SHAKE_OFF=0 -DPERCEPTION_ON=0", want)   # blanks of the empty default-off switches vary
                # F-RAM-DEV-OVERLAYS (a7fe80c2, #481): DEV_OVERLAYS follows each ELF's own SERIAL_VERBOSE (campaign Makefile ahead of SHADOW_BENCH, mk/mp.mk MP_DEV_OVERLAYS next to the MP serial stamp, just ahead of SERIAL_VERBOSE)
                self.assertEqual(want.count(" -DDEV_OVERLAYS=0 "), 1, obj)
                want = want.replace(" -DDEV_OVERLAYS=0 ", " ").replace(" -DSERIAL_VERBOSE=1 ", " -DDEV_OVERLAYS=1 -DSERIAL_VERBOSE=1 ")
            if obj == "build/bipmove.o":   # offset 2026-11-30: bipmove_decode_bench (the Mover page row) follows DEV_OVERLAYS like level.o, each ELF its own serial switch
                self.assertEqual(want.count(" -DDEV_OVERLAYS=0 "), 1, obj)
                want = want.replace(" -DDEV_OVERLAYS=0 ", " -DDEV_OVERLAYS=1 ")
            self.assertEqual(" ".join(got.replace(" -DDCE_MULTIPLAYER=1", "").split()), " ".join(want.split()), mobj)   # blanks: the empty `$(if ...)` of a default-off switch (TORCH_BUMP, PERF_MARKS) leaves one each
        self.assertNotIn("DCE_MULTIPLAYER", dry("all"))

    def test_mp_elf_has_its_own_version_stamp_with_the_image_counter(self):
        """The MP ELF is stamped with the same build number its image name gets (one counter: build_number.py next / name) into build/mp/version_stamp.h; the MP
        version (src/version.h HALO_MP_VERSION_*) is a label for src/ and the image name, never in the stamp or the counter."""
        mk = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn("MP_VERSION_STAMP = build/mp/version_stamp.h", mk)
        self.assertIn('HALO_BUILD_NUMBER %s', mk)
        self.assertIn('"$(BUILD_NUMBER)"', mk)   # the campaign Makefile's counter value: images at the campaign version
        self.assertNotIn("HALO_MP_LABEL", mk)
        self.assertIn("build/mp/version.o: EXTRA_CFLAGS += -include $(MP_VERSION_STAMP)", mk)
        self.assertIn("build/version_stamp.h", dry("all"))
        self.assertNotIn("build/mp/version_stamp.h", dry("all"))   # the campaign build never touches the MP stamp

    def test_mp_elf_links_the_mp_objects(self):
        links = [l for l in dry("mp-elf").splitlines() if l.startswith("kos-cc") and " -c " not in l]
        self.assertEqual(len(links), 1)
        self.assertIn("-o out/halo-dce-mp.elf ", links[0])
        self.assertNotRegex(links[0], r" build/(?!mp/)\S+\.o")
        for obj in MP_ONLY:
            self.assertIn(" " + obj + " ", links[0] + " ")
        self.assertIn(" -lppp", links[0])   # libppp (modem PPP) only in the MP link
        camp_links = [l for l in dry("all").splitlines() if l.startswith("kos-cc") and " -c " not in l]
        self.assertTrue(camp_links and all("-lppp" not in l and "net_kos" not in l and "menu_net" not in l for l in camp_links))

    def test_mp_clean_removes_only_the_mp_build_outputs(self):
        lines = [l for l in dry("mp-clean").splitlines() if l.strip()]
        self.assertEqual(len(lines), 1)
        words = lines[0].replace('"', "").split()
        self.assertEqual(words[:2], ["rm", "-f"])   # listed files, never -r
        paths = words[2:]
        self.assertIn("out/halo-dce-mp.elf", paths)
        self.assertIn("build/mp/level.o", paths)
        for p in paths:
            self.assertTrue(p.startswith("build/mp/") or p == "out/halo-dce-mp.elf", p)
            self.assertFalse(p.endswith(".cdi"), p)
        self.assertNotIn("build/mp", dry("clean"))

    def test_mp_disc_is_a_paritytest_image_of_disc3(self):
        out = dry("mp-disc")
        m = re.search(r'-e "(\S+)" -D "(\S+)" -o "(\S+)\.tmp\.cdi"', out)
        self.assertTrue(m, out[-1500:])
        self.assertEqual(m.group(1), "out/halo-dce-mp.elf")
        self.assertEqual(m.group(2), "assets_build/discs/disc3")
        self.assertTrue(m.group(3).endswith("-PARITYTEST"), m.group(3))
        self.assertIn('*-PARITYTEST.cdi) ;; *) echo "mp-disc:', out)   # the name guard runs first
        self.assertIn("never overwritten", out)
        self.assertIn("tools/devmode.py", out)
        self.assertIn("tools/scrub_build_identity.py", out)
        self.assertNotIn("--no-padding", out)   # release disc 3: padded (a real drive reads the outer edge faster)

    def test_exec_images_ride_on_the_image(self):
        """F15.exec: make disc and mp-disc add the plain exec images tools/mp_exec_image.py --disc picks for the staged folder (mkdcdisc -f); a campaign folder
        holding MP maps (the single image of both halves) builds the MP ELF first, a campaign-only folder does not."""
        camp = dry("disc")
        self.assertIn('tools/mp_exec_image.py --disc', camp)
        self.assertIn(r"--allow-overwrite $(tr -d '\r' < build/exec_files.txt)", camp)
        self.assertNotIn("-o out/halo-dce-mp.elf", camp)
        self.assertIn(r"--allow-overwrite $(tr -d '\r' < build/mp/exec_files.txt)", dry("mp-disc"))
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:   # inside the repo: make gets a relative path
            (Path(tmp) / "bloodgulch").mkdir()
            (Path(tmp) / "bloodgulch" / "mpgame.bin").write_bytes(b"g")
            both = dry("disc", None, "DISC_ASSETS=" + Path(tmp).relative_to(ROOT).as_posix())
        self.assertIn("-o out/halo-dce-mp.elf", both)   # the MP ELF's link, before the image
        self.assertLess(both.index("-o out/halo-dce-mp.elf"), both.index("tools/mp_exec_image.py --disc"))

    def test_mp_only_single_image_is_unpadded_and_named_mp(self):
        """F15.content (MP_PORT_PLAN.md sec 14.7): MP_PADDING=0 (the MULTIPLAYER-only single image) adds mkdcdisc --no-padding; the default name is the
        build counter's -mp name, still -PARITYTEST until her MP approval."""
        out = dry("mp-disc", None, "MP_PADDING=0", "MP_DISC_ASSETS=assets_build/disc_mp")
        m = re.search(r'-e "(\S+)" -D "(\S+)" -o "(\S+)\.tmp\.cdi" .*--no-padding', out)
        self.assertTrue(m, out[-1500:])
        self.assertEqual(m.group(2), "assets_build/disc_mp")
        self.assertRegex(m.group(3), r"halo-dce-v\d+\.\d\d-b\d+-mp\d+\.\d\d-PARITYTEST$")   # -mp0.15: the MP version label (percent spelling)

    def test_kos_stub_names_every_kos_prerequisite(self):   # a new $(KOS_BASE) prerequisite in mk/mp.mk must join KOS_SOURCES, or every dry run stops again
        mk = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")
        named = {p for line in mk.splitlines() if ":" in line and not line.startswith(("\t", "#"))
                 for p in re.findall(r"\$\(KOS_BASE\)/(\S+)", line.split(":", 1)[1])}
        self.assertEqual(named, set(KOS_SOURCES))
        stub = ROOT / kos_stub()
        for rel in KOS_SOURCES:
            self.assertTrue((stub / rel).is_file(), rel)


if __name__ == "__main__":
    unittest.main()
