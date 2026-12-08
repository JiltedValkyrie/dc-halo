"""Local provenance and pinned native profile tests; no gameplay readiness.

Native oracle uses git show at an exact revision. Private export check is opt-in
through explicit environment paths and never uploads or overwrites those inputs.
"""
import hashlib
import json
import os
from tests.opence_path import config_value
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from tests.opence_path import pinned_opence
import zlib
from tests import host_cc
from tools.net import opence_content as content

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def fixture():
    return content.encode([(0x55550000, 0, b"bipd"), (0x55550001, 1, b"jpt!"), (0x55550002, 2, b"proj")],
                          [0x55550001], [(0x55550002, [0x55550001, content.NONE, content.NONE, content.NONE])],
                          [hashlib.sha256(k).digest() for k in (b"map", b"tags", b"weapons")])


def duplicate_fixture(kind):
    """A valid CRC/size must not excuse duplicate full identities."""
    data = bytearray(fixture())
    if kind == "damage":
        data[172:172] = content.DAMAGE.pack(0x55550001, 1)
        struct.pack_into("<I", data, 12, 2)
    else:
        data += content.PROJECTILE.pack(0x55550002, 0x55550001, content.NONE, content.NONE, content.NONE, 1)
        struct.pack_into("<I", data, 16, 2)
    struct.pack_into("<I", data, 20, zlib.crc32(data[128:]))
    struct.pack_into("<I", data, 24, len(data))
    return data


def native_block(source, prefix, name):
    pattern = r"(?ms)^" + prefix + r"\s+" + re.escape(name) + r"\s*\{.*?^\};"
    match = re.findall(pattern, source)
    if len(match) != 1:
        raise ValueError("native declaration missing: " + name)
    return re.sub(r"\blong\b", "int32_t", re.sub(r"\bunsigned long\b", "uint32_t", match[0])).replace("wchar_t", "uint16_t")


def native_enum(source, marker):
    choices = [s for s in re.findall(r"(?ms)^enum(?:\s+\w+)?\s*\{.*?^\};", source) if marker in s]
    if len(choices) != 1:
        raise ValueError("native enum missing: " + marker)
    return choices[0]


def native_function(source, name):
    choices = re.findall(r"(?ms)^[^;{}\n]+\b" + re.escape(name) + r"\([^;{}]*\)\s*\n\{.*?^\}\n", source)
    if len(choices) != 1:
        raise ValueError("native function missing: " + name)
    return choices[0]


def oracle(root, tmp, short=False):
    """148 native bytes: the real Slayer builder; short=True then sets only the host's
    Quick Slay values (score_to_win 10, respawn_time 90 ticks, time_limit 5) through
    the real struct fields, before the real options default, as the server config does."""
    def read(path):
        return subprocess.check_output(["git", "-C", str(root), "show", content.REVISION + ":" + path], text=True)
    h = read("source/game/game_engine.h")
    game = read("source/game/game_engine.c")
    modes = read("port/linux/game/game_modes.c")
    shim = """#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
typedef uint8_t byte, boolean;
typedef uint16_t word;
typedef float real;
#define TRUE 1
#define FALSE 0
#define csmemset memset
#define SET_FLAG(a,b,v) ((a) = ((a) & ~(1u << (b))) | ((v) ? (1u << (b)) : 0))
#define TEST_FLAG(a,b) ((a) & (1u << (b)))
"""
    enums = [(h, "_game_variant_draw_object_in_motion_sensor_bit"), (h, "game_engine_slayer"),
             (h, "_friendly_fire_on"), (h, "_radar_players_all"), (h, "_loadout_category"),
             (h, "_loadout_weapon_none"), (h, "NUMBER_OF_VARIANT_VEHICLES"), (h, "_game_mode_none"),
             (h, "_gun_game_order_strongest_first"), (game, "_game_engine_weapons_normal"),
             (game, "_radar_motion_tracker"), (game, "_game_engine_vehicles_none"),
             (modes, "INFECTION_DEFAULT_INITIAL_ZOMBIES")]
    pieces = [shim] + [native_enum(s, m) for s, m in enums]
    for name in ("universal_variant", "ctf_variant", "slayer_variant", "king_variant", "oddball_variant", "race_variant"):
        pieces.append(native_block(h, "struct", name))
    pieces += [native_block(h, "union", "game_engine_variant"), native_block(h, "struct", "game_variant"),
               native_block(h, "struct", "game_variant_options"),
               native_function(modes, "game_modes_options_default"),
               native_function(game, "game_variant_options_default"),
               native_function(game, "build_game_variant_slayer")]
    pieces.append("""
_Static_assert(sizeof(struct game_variant)==104, "native variant");
_Static_assert(sizeof(struct game_variant_options)==44, "native options");
_Static_assert(offsetof(struct game_variant_options,loadout)==24, "native loadout offset");
_Static_assert(offsetof(struct game_variant_options,no_map_weapons)==27, "native map weapon offset");
_Static_assert(offsetof(struct game_variant,universal_variant.respawn_time)==48, "native respawn offset");
_Static_assert(offsetof(struct game_variant,universal_variant.score_to_win)==64, "native score offset");
_Static_assert(offsetof(struct game_variant_options,time_limit)==0 && sizeof(((struct game_variant_options*)0)->time_limit)==2, "native time limit");
int main(int argc, char **argv) { struct game_variant v; struct game_variant_options o; (void)argv;
#ifdef _WIN32
_setmode(_fileno(stdout), _O_BINARY);
#endif
build_game_variant_slayer(&v);
if (argc > 1) { v.universal_variant.score_to_win = 10; v.universal_variant.respawn_time = 90; }
game_variant_options_default(&v,&o);
if (argc > 1) o.time_limit = 5;
return fwrite(&v,1,sizeof(v),stdout)!=sizeof(v) || fwrite(&o,1,sizeof(o),stdout)!=sizeof(o); }
""")
    c = tmp / "native.c"; c.write_text("\n".join(pieces))
    exe = tmp / "native.exe"
    subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True, timeout=60)
    return subprocess.check_output([str(exe)] + (["short"] if short else []), timeout=10)


class ContentFormat(unittest.TestCase):
    def test_roundtrip_and_salted_ids(self):
        v = content.decode(fixture())
        self.assertEqual(len(v["tags"]), 3)
        self.assertEqual(v["damage"], [0x55550001])
        self.assertEqual(v["projectiles"][0][1][1], content.NONE)
        self.assertEqual(v["bytes"], 196)

    def test_malformed_files(self):
        data = fixture()
        for broken in (data[:20], data[:-1], data + b"x", data[:135] + bytes([data[135] ^ 1]) + data[136:]):
            with self.assertRaises(ValueError): content.decode(broken)
        for offset, value in ((4, 2), (8, 0), (12, 49), (16, 33), (28, 1)):
            broken = bytearray(data); struct.pack_into("<I" if offset != 4 else "<H", broken, offset, value)
            with self.assertRaises(ValueError): content.decode(broken)
        broken = bytearray(data); struct.pack_into("<I", broken, 128 + 4, 1)
        struct.pack_into("<I", broken, 20, zlib.crc32(broken[128:]))
        with self.assertRaises(ValueError): content.decode(broken)

    def test_complete_dcti(self):
        data = b"DCTI" + struct.pack("<I4sII", 1, b"dpib", 20, 1) + b"cyborg\0"
        self.assertEqual(content.tagindex_rows(data), [("bipd", "cyborg")])
        with self.assertRaises(ValueError): content.tagindex_rows(data[:-1])
        with self.assertRaises(ValueError): content.tagindex_rows(data[:16])

    def test_duplicate_full_identities(self):
        for kind in ("damage", "projectile"):
            with self.assertRaisesRegex(ValueError, "duplicate " + kind):
                content.decode(duplicate_fixture(kind))

    def test_native_link_is_opt_in_and_no_synthetic_readiness(self):
        self.assertNotIn("opence_content", (ROOT / "Makefile").read_text())
        make = (ROOT / "mk/mp.mk").read_text()
        self.assertRegex(make, r"(?m)^MP_OPENCE\s*\?=\s*0\s*$")
        guard = r"(?ms)^ifeq \(\$\(MP_OPENCE\),1\)\n(.*?)^endif\s*$"
        blocks = re.findall(guard, make)
        self.assertTrue(any("build/mp/opence_content.o" in body for body in blocks))
        self.assertNotIn("build/mp/opence_content.o", re.sub(guard, "", make))
        c = (ROOT / "src/net/opence_content.c").read_text()
        for name in ("malloc(", "calloc(", "realloc(", "socket(", "opence_session_precache_complete(", "opence_session_load_complete("):
            self.assertNotIn(name, c)

    def test_short_slayer_is_exact_and_narrow(self):
        """F-XP-SHORT-SLAYER: the only widening is three whole values, together; no rules bypass."""
        c = (ROOT / "src/net/opence_content.c").read_text()
        rules = c[c.index("static int rules_check"):c.index("int opence_content_profile")]   # rules_check holds rules_match's bytes
        self.assertIn("le32(s->map_rules + 156 + 24) == 90u", rules)
        self.assertIn("le32(s->map_rules + 156 + 40) == 10u", rules)
        self.assertIn("le16(s->ending + 8) == 5u", rules)
        self.assertEqual(len(re.findall(r"short_slayer &&", rules)), 3)
        self.assertIn("if (s->map_rules[156 + i] != wanted) return 0;", rules)
        self.assertIn("if (s->ending[8 + i] != wanted) return 0;", rules)
        self.assertEqual(rules.count("return 1"), 0)  # no early accept
        self.assertNotRegex(rules, r"(?i)permissive|skip|relax")
        for profile in ("OPENCE_PROFILE_ON_FOOT_WEAPONS", "OPENCE_PROFILE_ON_FOOT", "OPENCE_PROFILE_SLAYER"):
            self.assertIn(profile, rules + c[c.index("int opence_content_profile"):])

    def test_native_oracle_and_c_gates(self):
        source = pinned_opence()
        if not source or not CC:
            self.skipTest("requires OPENCE_SOURCE and host compiler")
        root = Path(source)
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            native = oracle(root, tmp)
            self.assertEqual(len(native), 148)
            (tmp / "native.bin").write_bytes(native)
            (tmp / "content.bin").write_bytes(fixture())
            short = oracle(root, tmp, short=True)
            self.assertEqual(len(short), 148)
            # Real OpenCE, three fields only: respawn_time, score_to_win, options time_limit.
            self.assertEqual([i for i in range(148) if native[i] != short[i]], [48, 64, 104])
            self.assertEqual((struct.unpack_from("<i", short, 48)[0], struct.unpack_from("<i", short, 64)[0],
                              struct.unpack_from("<h", short, 104)[0]), (90, 10, 5))
            (tmp / "short.bin").write_bytes(short)
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"],
                          ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]):
                if any("-fsanitize" in x for x in flags) and not host_cc.sanitizer_supported():
                    host_cc.skip_variant(self, "sanitize")   # no libasan / libubsan here
                    continue
                exe = tmp / "content.exe"
                subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                                "-I", str(ROOT / "src"), str(ROOT / "src/net/opence_content.c"),
                                str(ROOT / "tests/opence_content_test.c"), "-o", str(exe)], check=True, timeout=60)
                result = subprocess.run([str(exe), str(tmp / "native.bin"), str(tmp / "content.bin")], capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                print(result.stdout.strip())
                result = subprocess.run([str(exe), str(tmp / "native.bin"), str(tmp / "content.bin"), "--short", str(tmp / "short.bin")],
                                        capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                print(result.stdout.strip())
                for kind in ("damage", "projectile"):
                    invalid = tmp / (kind + ".bin")
                    invalid.write_bytes(duplicate_fixture(kind))
                    result = subprocess.run([str(exe), str(tmp / "native.bin"), str(invalid), "--reject"],
                                            capture_output=True, text=True, timeout=30)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_private_export_if_configured(self):
        names = ("OPENCE_CONTENT_MAP", "OPENCE_CONTENT_ASSETS", "OPENCE_CONTENT_DEFS")
        if not all(os.environ.get(n) for n in names):
            self.skipTest("private map/converted-assets/schema inputs not configured")
        source = Path(os.environ[names[0]]).read_bytes()
        assets = Path(os.environ[names[1]])
        ti, wp = (assets / "tagindex.bin").read_bytes(), (assets / "weapons.bin").read_bytes()
        info = json.loads((assets / "weapons.json").read_text())
        data = content.export(source, ti, wp, info, os.environ[names[2]])
        v = content.decode(data)
        self.assertEqual(len(v["tags"]), len(content.tagindex_rows(ti)))
        self.assertEqual(v["hashes"], [hashlib.sha256(x).hexdigest() for x in (source, ti, wp)])
        # Same counts/hashes in evidence cannot excuse corrupt actual input.
        changed = bytearray(wp); changed[struct.unpack_from("<I", wp, 56)[0] + 4] ^= 1
        with self.assertRaisesRegex(ValueError, "damage definition mismatch"):
            content.export(source, ti, changed, info, os.environ[names[2]])
        wrong = json.loads(json.dumps(info)); wrong["damage"][0]["tag"] = 0
        with self.assertRaises(ValueError): content.export(source, ti, wp, wrong, os.environ[names[2]])
        # Identical fields in a different jpt! are insufficient: every record
        # must be reached through the actual source dependency and binary slot.
        changed = bytearray(wp); meleeoff, = struct.unpack_from("<I", wp, 76)
        changed[meleeoff + 32] = 255
        with self.assertRaisesRegex(ValueError, "damage binding mismatch"):
            content.export(source, ti, changed, info, os.environ[names[2]])
        pinned = pinned_opence()
        if not CC or not pinned:
            self.skipTest("private C reader requires host compiler and pinned native oracle")
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            (tmp / "native.bin").write_bytes(oracle(Path(pinned), tmp))
            (tmp / "content.bin").write_bytes(data)
            exe = tmp / "private-reader.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                            "-I", str(ROOT / "src"), str(ROOT / "src/net/opence_content.c"),
                            str(ROOT / "tests/opence_content_test.c"), "-o", str(exe)], check=True, timeout=60)
            result = subprocess.run([str(exe), str(tmp / "native.bin"), str(tmp / "content.bin"), "--private"],
                                    capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            print(result.stdout.strip())
        print(f"private source verified: tags={len(v['tags'])} damage={len(v['damage'])} projectiles={len(v['projectiles'])} bytes={len(data)} sha256={hashlib.sha256(data).hexdigest()}")


class ContentStorage(unittest.TestCase):
    def test_admission_keeps_no_static_storage(self):
        """Review (performance, RAM): the broadband rule check compares in place; opence_content.o holds no zero-initialised
        static (a static settings copy was 562 B of BSS on SH-4). The object's symbol table, built as the game builds it (-Os)."""
        nm = shutil.which("nm")
        if not CC or not nm:
            self.skipTest("needs a host compiler and nm")
        with tempfile.TemporaryDirectory() as tmp:
            obj = Path(tmp) / "opence_content.o"
            subprocess.run([CC, "-std=gnu11", "-Os", "-ffast-math", "-c", "-DDCE_CHUPATHINGY_POC=1", "-DDCE_OPENCE_WORLD_PROBE=1",
                            "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                            str(ROOT / "src/net/opence_content.c"), "-o", str(obj)], check=True, timeout=120)
            symbols = subprocess.run([nm, "-S", str(obj)], capture_output=True, text=True, check=True).stdout.splitlines()
        writable = [s for s in symbols if len(s.split()) >= 4 and s.split()[2] in "bBcC"]   # zero-initialised statics (.bss / common)
        writable = [s for s in writable if s.split()[3].split(".")[0] not in ("cached", "cached_crc", "cached_key")]   # the pin check's one-entry CRC cache (cac6fa91, 13 B): not the settings copy
        self.assertEqual(writable, [], "\n".join(writable))

    def test_admission_copies_no_settings_onto_the_stack(self):
        """Review (performance, game-thread stack): the loose check reads the settings in place; no function of opence_content.o
        holds an opence_settings_t (562 B) in its frame (a stack copy cost 562 B and a memcpy per admission check, and the
        lobby re-checks its ticket every frame). -fstack-usage of the object built as the game builds it (-Os)."""
        if not CC:
            self.skipTest("needs a host compiler")
        with tempfile.TemporaryDirectory() as tmp:
            obj = Path(tmp) / "opence_content.o"
            subprocess.run([CC, "-std=gnu11", "-Os", "-ffast-math", "-fstack-usage", "-c", "-DDCE_CHUPATHINGY_POC=1",
                            "-DDCE_OPENCE_WORLD_PROBE=1", "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                            str(ROOT / "src/net/opence_content.c"), "-o", str(obj)], check=True, timeout=120)
            frames = [line.split("\t") for line in (Path(tmp) / "opence_content.su").read_text().splitlines() if line]
        big = [f for f in frames if len(f) >= 2 and f[1].strip().isdigit() and int(f[1]) >= 512]
        self.assertEqual(big, [], big)


if __name__ == "__main__":
    unittest.main()
