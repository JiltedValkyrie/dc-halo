"""Bounded native wire codec tests; no sockets, game assets or runtime claims.

Set OPENCE_SOURCE to a local OpenCE checkout for the independent native oracle.
Source is read with git show at the exact revision, never from mutable files.
Set TMPDIR/TEMP to the assigned scratch volume before running these tests.
"""
import hashlib
import os
from tests import host_cc
from tests.opence_path import config_value
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
from tests.opence_path import pinned_opence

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
                       r"\([^;{}]*\)\s*\n\{.*?^\}\n", source)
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
#ifdef _WIN32
#include <io.h>
#endif
#include <string.h>
typedef uint8_t byte, boolean;
typedef uint16_t word;
typedef uint16_t message_header;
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
#define NUMBER_OF_UNIT_GRENADE_TYPES 2
#define MAXIMUM_WEAPONS_PER_UNIT 4
#define HALO_PORT_MAXIMUM_NETWORK_PLAYERS 128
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
_Static_assert(sizeof(struct distributed_inventory)==64,"inventory ABI");
_Static_assert(sizeof(struct distributed_object_state)==44,"state ABI");
_Static_assert(sizeof(struct distributed_player_statistics)==64,"statistics ABI");
_Static_assert(sizeof(struct distributed_damage_event)==108,"event ABI");
_Static_assert(sizeof(struct slayer_network_state)==1408,"Slayer ABI");
_Static_assert(sizeof(struct aim_assist_policy_message)==12,"aim policy ABI");
_Static_assert(sizeof(struct shield_effects_message)==12,"shield policy ABI");
_Static_assert(sizeof(struct distributed_pickup)==8,"pickup ABI");
_Static_assert(sizeof(struct distributed_fire_origin)==8,"fire origin ABI");
static void emit(int kind,void const *data,size_t size) {
    putchar(kind); putchar((int)(size&255)); putchar((int)(size>>8)); fwrite(data,1,size,stdout);
}
int main(void) {
#ifdef _WIN32
    _setmode(1, 0x8000);   /* _O_BINARY: the vectors are raw bytes (0x0a, 0x1a) */
#endif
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
    {
        struct distributed_fire_origin f={0};
        f.player_index=127;f.offset.i=-1024;f.offset.j=512;f.offset.k=256;
        emit('F',&f,sizeof(f));
    }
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
    {
        struct distributed_inventory inv={0};
        inv.unit_index=(int32_t)0x81231fffU; inv.grenade_counts[1]=16; inv.current_weapon_index=3;
        for(n=0;n<4;n++) inv.weapon_indices[n]=NONE;
        inv.weapon_indices[3]=(int32_t)0xabcd0009U;
        inv.rounds_total[3][1]=1234; inv.rounds_loaded[3][1]=-3; inv.age[3]=65535;
        emit('V',&inv,sizeof(inv));
    }
    {
        struct distributed_player_statistics s={0};
        s.player_index=127; s.statistics.sort_key=-123; s.statistics.games_played=321;
        s.statistics.games_won=11; s.statistics.kills_in_a_row=9;
        s.statistics.multiple_kills=3; s.statistics.last_kill_time=12345;
        s.statistics.kills[3]=333; s.statistics.assists[2]=222;
        s.statistics.friendly_fire_kills=5; s.statistics.deaths=99; s.statistics.suicides=2;
        s.statistics.shots_fired=INT32_MAX; s.statistics.shots_hit=1234567;
        s.statistics.seconds_online=7654321; s.statistics.killed_teammate_since_last_death=1;
        s.statistics.custom_data_size=2;
        s.statistics.multiplayer_statistics.slayer_statistics.ignored=0x1234;
        emit('S',&s,sizeof(s));
    }
    for(mask=0;mask<8;mask++) {
        struct distributed_relayed_action a={0}; byte encoded[20]; word size;
        a.player_index=127; a.desired_weapon_index=3; a.desired_grenade_index=1; a.desired_zoom_level=-1;
        a.yaw=-12345; a.pitch=23456; a.throttle_i=-127; a.throttle_j=127; a.primary_trigger=231;
        a.control_flags[0]=0x8505;
        for(n=1;n<4;n++) a.control_flags[n]=(word)(a.control_flags[n-1] ^ ((mask&(1u<<(n-1)))?(1u<<n):0));
        size=distributed_relayed_action_write(&a,encoded); emit('A',encoded,size);
    }
    for(n=0;n<2;n++) {
        struct distributed_object_state s={0};
        s.object_index=(int32_t)0x81231fffU; s.flags=n?63:0; s.time=-12345;
        s.position=(real_point3d){1,2,3}; s.forward.i=32767; s.up.k=32767;
        s.translational_velocity.j=-1024; s.angular_velocity.k=4096;
        emit('T',&s,sizeof(s));
    }
    for(n=0;n<4;n++) {
        struct distributed_damage_event d={0};
        d.kind=(byte)n; d.player_index=127; d.kill_flags=n==2?7:0;
        d.object_index=n==0?NONE:(int32_t)0x81231fffU;
        d.damage.definition_index=(int32_t)0x9abc4567U;
        d.damage.owner_player_index=NO_PLAYER; d.damage.owner_object_index=NONE; d.damage.owner_team_index=NONE;
        d.damage.origin=(real_point3d){1,2,3}; d.damage.direction.j=1;
        d.damage.scale=2.5f; d.damage.multiplier=3.5f;
        d.being_damaged_flags=0x12345678; d.shield_damage=0.5f; d.body_damage=0.25f;
        d.body_damage_multiplier=1.25f; d.total_damage=3; d.body_part=-1; d.node_index=-1;
        d.region_index=7; d.material_index=123; d.killer_score=-456;
        emit('D',&d,sizeof(d));
    }
    {
        struct slayer_network_state state={0}; byte payload[1412]; int32_t postgame=3;
        memset(state.targets,NO_PLAYER,sizeof(state.targets));
        state.globals.team_score[3]=-123; state.globals.individual_score[127]=987;
        state.targets[127]=17; state.speeds[127]=65535;
        memcpy(payload,&postgame,4); memcpy(payload+4,&state,sizeof(state)); emit('R',payload,sizeof(payload));
    }
    {
        struct distributed_player_ping ping={0}; ping.player_index=127; ping.milliseconds=65535;
        emit('P',&ping,sizeof(ping));
    }
    for(n=0;n<2;n++) {
        struct aim_assist_policy_message policy={0}; policy.block_mouse=(word)n;
        emit('M',(byte*)&policy+sizeof(policy.header),sizeof(policy)-sizeof(policy.header));
    }
    for(n=0;n<7;n++) {
        struct shield_effects_message policy;
        shield_effects_message_make(&policy,(short)n);
        emit('E',(byte*)&policy+sizeof(policy.header),sizeof(policy)-sizeof(policy.header));
    }
    for(n=0;n<5;n++) {
        struct distributed_pickup pickup={0}; pickup.player_index=127;
        pickup.kind=(byte)n; pickup.count=n==1?120:0; pickup.definition_index=(int32_t)0x9abc4567U;
        emit('K',&pickup,sizeof(pickup));
    }
    {
        /* network_distributed.c:4025-4071 copies strlen bytes then NUL. */
        char text[160]={0}; emit('N',text,1);
        text[0]='H';text[1]='i';text[2]='\n';text[3]=(char)0xff;text[4]=0;
        emit('N',text,5);
    }
    return ferror(stdout)?1:0;
}
"""


class DistributedCodec(unittest.TestCase):
    def compile(self, folder, flags=()):
        if not CC:
            self.skipTest("needs host C compiler")
        host_cc.skip_unless_sanitizer(self, flags, CC)
        exe = Path(folder) / "distributed.exe"
        subprocess.run([host_cc.cc_for(flags, CC), "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic",
                        *flags, "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"), str(ROOT / "src/net/opence_distributed.c"), str(ROOT / "src/net/dce_compact.c"),
                        str(ROOT / "tests/opence_distributed_test.c"), "-lm", "-o", str(exe)],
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

    def test_axis_normalise_is_sh4zam_and_says_approximate(self):
        # SH4ZAM review 2026-11-09: one helper for both received-axis paths, shz_mag_sqr3f instead of the hand x*x+y*y+z*z, and a comment that
        # calls the SH-4 scale what it is (fsrra, approximate). Host values stay bit-identical (the SW backend is the same expression).
        source = (ROOT / "src/net/opence_distributed.c").read_text(encoding="utf-8")
        self.assertNotIn("vectors[i][0] * vectors[i][0]", source)
        self.assertNotIn("Exact normalise", source)
        self.assertIn("const float m = shz_mag_sqr3f(v[0], v[1], v[2]);", source)
        self.assertIn("fsrra approximation", source)
        self.assertEqual(source.count("if (!axis_normalise(vectors[i])) return OPENCE_DIST_"), 2)

    @unittest.skipUnless(os.environ.get("OPENCE_CODEC_SANITIZE"), "opt-in host ASan/UBSan")
    def test_sanitizers(self):
        self.run_fixture(SANITIZERS)

    def test_native_source_oracle(self):
        source = pinned_opence()
        if not source:
            self.skipTest("set OPENCE_SOURCE for pinned native source oracle")
        paths = {
            "distributed": "port/linux/game/network_distributed.c",
            "header": "port/linux/game/network_distributed.h",
            "objects": "port/linux/game/network_objects.c",
            "damage": "port/linux/game/network_damage.c",
            "players": "source/game/players.h",
            "game": "source/game/game.h",
            "slayer": "source/game/game_engine_slayer.c",
            "aim": "port/linux/game/network_aim_assist.c",
            "shield": "port/linux/game/network_shield_effects.c",
        }
        sources = {}
        for key, path in paths.items():
            raw = subprocess.run(["git", "-C", source, "show", f"{REVISION}:{path}"],
                                 check=True, capture_output=True, timeout=30).stdout
            sources[key] = raw.decode()
            print(path, hashlib.sha256(raw).hexdigest())
        distributed = sources["distributed"]
        pieces = [SHIM, native_struct(sources["header"], "distributed_vector"),
                  native_struct(sources["header"], "distributed_message_header")]
        pieces += [native_enum(distributed, marker) for marker in
                   ["_distributed_unit_alive_bit", "_distributed_unit_part_riding_bit"]]
        pieces += [native_struct(sources["game"], name + "_statistics") for name in
                   ["slayer", "ctf", "oddball", "king", "race"]]
        unions = re.findall(r"(?m)^union multiplayer_statistics\s*\{[^{}]*\};", sources["game"])
        self.assertEqual(len(unions), 1)
        pieces += unions
        pieces += [native_struct(sources[key], name) for key, name in [
            ("distributed", "distributed_unit_state"), ("players", "player_action"),
            ("distributed", "distributed_player_input"), ("objects", "distributed_object_change"),
            ("damage", "distributed_damage"), ("damage", "distributed_hit_report"),
            ("damage", "distributed_fire_origin"),
            ("objects", "distributed_inventory"), ("objects", "distributed_object_state"),
            ("game", "game_statistics"), ("distributed", "distributed_player_statistics"),
            ("distributed", "distributed_relayed_action"), ("damage", "distributed_damage_event"),
            ("slayer", "slayer_globals"), ("slayer", "slayer_network_state"),
            ("distributed", "distributed_player_ping"), ("distributed", "distributed_pickup"),
            ("aim", "aim_assist_policy_message"), ("shield", "shield_effects_message")]]
        pieces += [native_function(distributed, name) for name in
                   ["distributed_put", "distributed_unit_state_write", "distributed_relayed_action_write"]]
        pieces.append(native_function(sources["shield"], "shield_effects_message_make"))
        pieces.append(ORACLE_MAIN)
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            oracle_source = folder / "native.c"
            oracle_source.write_text("\n".join(pieces))
            native = folder / "native.exe"
            subprocess.run([CC, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic",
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
                self.assertIn("native oracle records 137", result.stdout)
                print(result.stdout.strip())

    def test_probe_only_runtime_link_and_no_allocator(self):
        self.assertNotIn("opence_distributed", (ROOT / "Makefile").read_text())
        # The real world probe now consumes the codec. Keep it inside both
        # native admission and the separate default-off world-probe guard.
        guards = []
        links = 0
        for line in (ROOT / "mk/mp.mk").read_text().splitlines():
            if line.startswith(("ifeq", "ifneq", "ifdef", "ifndef")):
                guards.append(line)
            elif line == "endif":
                guards.pop()
            elif "opence_distributed.o" in line:
                self.assertIn("ifeq ($(MP_OPENCE),1)", guards)
                self.assertIn("ifeq ($(MP_OPENCE_WORLD_PROBE),1)", guards)
                links += 1
        self.assertEqual(links, 1)
        code = (ROOT / "src/net/opence_distributed.c").read_text()
        for call in ["malloc(", "calloc(", "realloc(", "socket(", "recv(", "send(", "sleep("]:
            self.assertNotIn(call, code)


if __name__ == "__main__":
    unittest.main()
