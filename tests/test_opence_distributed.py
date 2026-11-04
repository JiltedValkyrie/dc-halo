"""Bounded native wire codec tests; no sockets, game assets or runtime claims.

Set OPENCE_SOURCE to a local OpenCE checkout for the independent native oracle.
Source is read with git show at the exact revision, never from mutable files.
Set TMPDIR/TEMP to the assigned scratch volume before running these tests.
"""
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
REVISION = "899219cc0a14b03bc12f0517a1e9ee4c37158af8"
CC = shutil.which(os.environ.get("CC", "gcc"))
SANITIZERS = ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]


def native_struct(source, name):
    found = re.findall(r"(?m)^struct " + re.escape(name) + r"\s*\{[^{}]*\};", source)
    if len(found) != 1:
        raise ValueError(f"expected one native struct {name}")
    # Native ABI uses 32-bit long. Only declarations change to exact-width types
    # for a 64-bit host compiler; wire offset/size assertions remain mandatory.
    return re.sub(r"\blong\b", "int32_t", re.sub(r"\bunsigned long\b", "uint32_t", found[0]))


def native_function(source, name):
    found = re.findall(r"(?ms)^static [^;{}\n]+\b" + re.escape(name) +
                       r"\(\n.*?^\}\n", source)
    if len(found) != 1:
        raise ValueError(f"expected one native function {name}")
    return found[0]


def native_enum(source, marker):
    found = [s for s in re.findall(r"(?ms)^enum\s*\{.*?^\};", source) if marker in s]
    if len(found) != 1:
        raise ValueError(f"expected one native enum {marker}")
    return found[0]


SHIM = r"""
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t byte, boolean;
typedef uint16_t word;
typedef float real;
typedef struct { float x,y,z; } real_point3d;
typedef struct { float i,j,k; } real_vector3d;
typedef struct { float r,g,b; } real_rgb_color;
typedef struct { float yaw,pitch; } real_euler_angles2d;
typedef struct { float i,j; } real_vector2d;
#define TRUE 1
#define FALSE 0
#define NONE (-1)
#define NO_PLAYER 255
#define NUMBER_OF_PLAYER_POWERUPS 2
#define NUMBER_OF_OBJECT_CHANGE_COLORS 4
#define MAXIMUM_REGIONS_PER_OBJECT 8
#define DISTRIBUTED_INPUT_HISTORY 4
#define DISTRIBUTED_UNIT_STATE_MINIMUM_SIZE 3
#define DISTRIBUTED_UNIT_SCALE 32767.0f
#define TEST_FLAG(f,b) (((f) >> (b)) & 1)
#define SET_FLAG(f,b,v) ((f) = ((f) & ~(1u << (b))) | ((v) ? (1u << (b)) : 0))
#define csmemcpy memcpy
"""

ORACLE_MAIN = r"""
_Static_assert(sizeof(struct distributed_object_change)==132,"object ABI");
_Static_assert(offsetof(struct distributed_object_change,region_permutations)==124,"regions ABI");
_Static_assert(sizeof(struct distributed_player_input)==52,"input ABI");
_Static_assert(offsetof(struct distributed_player_input,action)==12,"action ABI");
_Static_assert(offsetof(struct distributed_player_input,control_flags)==44,"history ABI");
_Static_assert(sizeof(struct distributed_damage)==68,"damage ABI");
_Static_assert(sizeof(struct distributed_hit_report)==108,"hit ABI");
_Static_assert(offsetof(struct distributed_hit_report,host_time)==104,"tick ABI");
static void emit(int kind,void const *data,size_t size) {
    putchar(kind); putchar((int)size); fwrite(data,1,size,stdout);
}
int main(void) {
    struct distributed_object_change o={0};
    struct distributed_player_input i={0};
    struct distributed_hit_report h={0};
    unsigned n, mode, mask;
    uint32_t endian=1;
    if (*(byte*)&endian!=1) return 2; /* native raw structs are LE */
    o.flags=7; o.owner_player_index=127; o.forced_shader_permutation_index=213;
    o.object_index=(int32_t)0x81231fffU; o.definition_index=(int32_t)0x9abc4567U;
    o.owner_team_index=-1; o.variant_number=13;
    o.position.x=1; o.position.y=2; o.position.z=3;
    o.forward.i=1; o.up.k=1; o.translational_velocity.i=-0.25f;
    o.angular_velocity.j=0.125f; o.change_colors[3].b=0.75f;
    for(n=0;n<8;n++) o.region_permutations[n]=(byte)(240+n);
    emit('O',&o,sizeof(o));
    memset(&o,0,sizeof(o)); o.change=1; o.object_index=(int32_t)0x81231fffU;
    emit('O',&o,sizeof(o));
    i.player_index=127; i.structure_bsp_index=255; i.coop_no_friendly_fire=1;
    i.tick=INT32_MIN; i.host_time=INT32_MAX;
    i.action.control_flags=0x8305; i.action.desired_facing.yaw=1.25f;
    i.action.desired_facing.pitch=-0.5f; i.action.throttle.i=-1;
    i.action.throttle.j=0.25f; i.action.primary_trigger=1;
    i.action.desired_weapon_index=3; i.action.desired_grenade_index=-1;
    i.action.desired_zoom_level=32767;
    i.control_flags[0]=0x8305; i.control_flags[1]=0xffff; i.control_flags[2]=0x1234;
    emit('I',&i,sizeof(i));
    h.object_index=(int32_t)0x81231fffU; h.damage.definition_index=(int32_t)0x9abc4567U;
    h.damage.flags=0x12345678; h.damage.owner_player_index=127;
    h.damage.owner_team_index=-1; h.damage.owner_object_index=0x12340009;
    h.damage.origin=(real_point3d){1,2,3}; h.damage.epicenter=(real_point3d){-2,-3,-4};
    h.damage.direction.j=1; h.damage.scale=1.5f; h.damage.multiplier=2.25f;
    h.damage.material_effect_scale=0.5f; h.damage.material_type=-1;
    h.target_position=(real_point3d){5,6,7}; h.object_normal.k=-1;
    h.node_index=-1; h.region_index=7; h.material_index=1023; h.has_normal=1;
    h.host_time=0x12345678; emit('H',&h,sizeof(h));
    for(mode=0;mode<4;mode++) for(mask=0;mask<32;mask++) {
        struct distributed_unit_state u={0}; byte encoded[64]; word size;
        if ((mask&2) && !(mode&1)) continue;
        u.player_index=127; u.flags=(byte)(1 | ((mode&1)?2:0) | ((mode&2)?128:0));
        u.unit_index=(int32_t)0x81231fffU;
        u.vehicle_index=(mask&1)?0x12340009:NONE; u.seat_index=5;
        u.position=(real_point3d){1,2,3}; u.velocity.j=-1024; u.forward.i=32767;
        u.up.k=32767; if(mask&2) {u.up.j=32767; u.up.k=0;}
        u.predicted_time=-12345; u.body_vitality=65535; u.shield_vitality=16384;
        if(mask&4) {u.current_body_damage=16384;u.recent_body_damage=1;
                   u.current_shield_damage=123;u.recent_shield_damage=65535;}
        if(mask&8) {u.powerup_durations[0]=17;u.powerup_durations[1]=1234;}
        if(mask&16) {u.unit_flags=3;u.active_camouflage=111;}
        size=distributed_unit_state_write(&u,TRUE,encoded); emit('U',encoded,size);
    }
    for(n=0;n<2;n++) {
        struct distributed_unit_state u={0}; byte encoded[64]; word size;
        u.player_index=127; u.killing_player_index=n?17:NO_PLAYER;
        size=distributed_unit_state_write(&u,TRUE,encoded); emit('U',encoded,size);
    }
    return ferror(stdout)?1:0;
}
"""


class DistributedCodec(unittest.TestCase):
    def compile(self, folder, flags=()):
        if not CC:
            self.skipTest("needs host C compiler")
        exe = Path(folder) / "distributed.exe"
        subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic",
                        *flags, "-I", str(ROOT / "src"), str(ROOT / "src/net/opence_distributed.c"),
                        str(ROOT / "tests/opence_distributed_test.c"), "-o", str(exe)],
                       check=True, capture_output=True, text=True, timeout=60)
        return exe

    def run_fixture(self, flags=()):
        with tempfile.TemporaryDirectory() as tmp:
            exe = self.compile(tmp, flags)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("opence_distributed: 0 failures", result.stdout)
        print(result.stdout.strip())

    def test_strict(self):
        self.run_fixture()

    def test_fast_math(self):
        self.run_fixture(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])

    @unittest.skipUnless(os.environ.get("OPENCE_CODEC_SANITIZE"), "opt-in host ASan/UBSan")
    def test_sanitizers(self):
        self.run_fixture(SANITIZERS)

    def test_native_source_oracle(self):
        source = os.environ.get("OPENCE_SOURCE")
        if not source:
            self.skipTest("set OPENCE_SOURCE for pinned native source oracle")
        paths = {
            "distributed": "port/linux/game/network_distributed.c",
            "header": "port/linux/game/network_distributed.h",
            "objects": "port/linux/game/network_objects.c",
            "damage": "port/linux/game/network_damage.c",
            "players": "source/game/players.h",
        }
        sources = {}
        for key, path in paths.items():
            raw = subprocess.run(["git", "-C", source, "show", f"{REVISION}:{path}"],
                                 check=True, capture_output=True, timeout=30).stdout
            sources[key] = raw.decode()
            print(path, hashlib.sha256(raw).hexdigest())
        distributed = sources["distributed"]
        pieces = [SHIM, native_struct(sources["header"], "distributed_vector")]
        pieces += [native_enum(distributed, marker) for marker in
                   ["_distributed_unit_alive_bit", "_distributed_unit_part_riding_bit"]]
        pieces += [native_struct(sources[key], name) for key, name in [
            ("distributed", "distributed_unit_state"), ("players", "player_action"),
            ("distributed", "distributed_player_input"), ("objects", "distributed_object_change"),
            ("damage", "distributed_damage"), ("damage", "distributed_hit_report")]]
        pieces += [native_function(distributed, name) for name in
                   ["distributed_put", "distributed_unit_state_write"]]
        pieces.append(ORACLE_MAIN)
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            oracle_source = folder / "native.c"
            oracle_source.write_text("\n".join(pieces))
            native = folder / "native.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            str(oracle_source), "-o", str(native)], check=True, timeout=60,
                           capture_output=True, text=True)
            vectors = subprocess.run([str(native)], check=True, capture_output=True, timeout=30).stdout
            vector_file = folder / "native.bin"
            vector_file.write_bytes(vectors)
            print("native vectors", len(vectors), hashlib.sha256(vectors).hexdigest())
            configurations = [[], ["-ffast-math"]]
            if os.environ.get("OPENCE_CODEC_SANITIZE"):
                configurations.append(SANITIZERS)
            for flags in configurations:
                exe = self.compile(tmp, flags)
                result = subprocess.run([str(exe), "--oracle", str(vector_file)],
                                        capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn("native oracle records 102", result.stdout)
                print(result.stdout.strip())

    def test_no_runtime_link_or_allocator(self):
        for name in ["Makefile", "mk/mp.mk"]:
            self.assertNotIn("opence_distributed", (ROOT / name).read_text())
        code = (ROOT / "src/net/opence_distributed.c").read_text()
        for call in ["malloc(", "calloc(", "realloc(", "socket(", "recv(", "send(", "sleep("]:
            self.assertNotIn(call, code)


if __name__ == "__main__":
    unittest.main()
