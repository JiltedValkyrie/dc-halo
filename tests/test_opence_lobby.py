"""Real menu/native lifecycle over delayed synthetic worker/link boundaries.

Native settings come from the independently compiled pinned native Slayer
builder. These tests are not playable, Flycast, hardware or WAN evidence.
"""
import os
from tests.opence_path import config_value
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from tests.opence_path import pinned_opence
from tests.test_opence_content import oracle
from tests.test_opence_session import settings_record, fragments
from tools.net import opence_session as wire
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class NativeLobby(unittest.TestCase):
    def test_host_settings_choose_the_checked_map(self):
        if not CC:
            self.skipTest("needs host C compiler")
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "map_lobby"
            subprocess.run([CC, "-std=c11", "-fasm", "-O1", "-Wall", "-Wextra", "-Wno-unused-parameter", "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1",
                            "-DDCE_CHUPATHINGY_POC=1", "-DDCE_OPENCE_WORLD_PROBE=1", "-I", str(ROOT / "src"), "-I", str(ROOT / "tests/stubs"),
                            str(ROOT / "tests/opence_lobby_map_test.c"), str(ROOT / "src/net/opence_lobby.c"),
                            str(ROOT / "src/net/opence_content.c"), "-o", str(exe)], check=True)
            done = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(done.returncode, 0, done.stdout)

    def test_actual_icon_arena_lifetime_and_restore(self):
        if not CC:
            self.skipTest("needs host C compiler")
        source = (ROOT / "src/main.c").read_text()
        start = source.index("static union { opence_lobby_t native;")
        end = source.index("\n#else\nstatic void difficulty_icons_load", start)
        actual = source[start:end]
        prefix = r'''#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "net/opence_lobby.h"
static const char *fixture;
static menu_icons_t held;
static int hook, invalidations, frame_cache, bad;
static void menu_frame_icon(void) {}
static void menu_frame_set_icons(const menu_icons_t *p) { held.pixels=p?p->pixels:NULL; }
static void menu_draw_set_icon_hook(void (*p)(void)) { hook=p!=NULL; }
static void menu_cache_invalidate(int *p) { (void)p;++invalidations; }
static FILE *fixture_fopen(const char *path,const char *mode) {
    if(strcmp(path,"/cd/difficulty.argb"))return NULL;
    return bad?NULL:fopen(fixture,mode);
}
#define disc_fread fread
#define disc_fopen fixture_fopen
'''
        suffix = r'''
#define CHECK(x) do { if(!(x)){printf("FAIL %d: %s\n",__LINE__,#x);return 1;} }while(0)
int main(int argc,char **argv) {
    if(argc!=2)return 2;
    fixture=argv[1];difficulty_icons_load();CHECK(held.pixels && hook);
    uint16_t saved[MENU_NATIVE_ARENA_BYTES/2];memcpy(saved,held.pixels,sizeof saved);
    uint32_t g=0;CHECK(!menu_native_arena_acquire(0,&g));
    CHECK(!menu_native_arena_acquire(MENU_NATIVE_ARENA_BYTES+1,&g));
    CHECK(!menu_native_arena_acquire(1,NULL));
    void *p=menu_native_arena_acquire(sizeof(opence_lobby_t),&g);
    CHECK(p && g==1 && !held.pixels && !hook);
    CHECK((uintptr_t)p%_Alignof(opence_lobby_t)==0);
    CHECK(!menu_native_arena_acquire(sizeof(opence_lobby_t),&g));
    memset(p,0xde,sizeof(opence_lobby_t));difficulty_icons_load();CHECK(!held.pixels);
    menu_native_arena_release(NULL);CHECK(!held.pixels && !invalidations);
    menu_native_arena_release(p);CHECK(held.pixels && hook && invalidations==1);
    CHECK(!memcmp(saved,held.pixels,sizeof saved));
    menu_native_arena_release(p);CHECK(invalidations==1);
    p=menu_native_arena_acquire(sizeof(opence_lobby_t),&g);CHECK(p && g==2);
    bad=1;menu_native_arena_release(p);CHECK(!held.pixels && !hook && invalidations==2);
    native_arena_generation=0x7fffffffu;CHECK(!menu_native_arena_acquire(sizeof(opence_lobby_t),&g));
    printf("native arena: exact pixels restored; generation and lifetime gates passed\n");return 0;
}
'''
        host_cc.skip_unless_sanitizer(self, ["-fsanitize=address,undefined"], CC)
        with tempfile.TemporaryDirectory(prefix="native-arena-") as tmp:
            tmp = Path(tmp)
            c = tmp / "actual_arena.c"
            c.write_text(prefix + actual + suffix)
            pixels = bytes((i * 17 + 3) & 255 for i in range(8960))
            fixture = tmp / "difficulty.argb"
            fixture.write_bytes(struct.pack("<4sHHHH", b"DIF1", 32, 35, 4, 0) + pixels)
            exe = tmp / "arena.exe"
            subprocess.run([host_cc.cc_for(['-fsanitize'], CC), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=address,undefined", "-I", str(ROOT / "src"), str(c), "-o", str(exe)],
                           check=True, timeout=60)
            result = subprocess.run([str(exe), str(fixture)], capture_output=True, text=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("exact pixels restored", result.stdout)

    def lifecycle(self, probe=False, clock=False):
        if not CC:
            self.skipTest("needs host C compiler")
        source = pinned_opence()
        if not source:
            self.skipTest("needs pinned native source for settings oracle")
        source = Path(source)
        with tempfile.TemporaryDirectory(prefix="native-lobby-") as tmp:
            tmp = Path(tmp)
            native = oracle(source, tmp)
            if probe:
                # Exact separately configured host profile; native default
                # oracle supplies every other byte. Not default Slayer.
                native = bytearray(native)
                native[24+48] = 1
                for i in (10, 11, 24, 27):
                    native[104+i] = 1
            initial = bytearray(settings_record())
            initial[0xA4:0xA4+104] = native[:104]
            initial[13088:13132] = native[104:]
            populated = bytearray(initial)
            struct.pack_into("<H", populated, wire.PLAYER_COUNT_OFFSET, 2)
            for index, (name, machine) in enumerate((("DCE", 1), ("PC", 0))):
                at = wire.PLAYER_OFFSET + index * 32
                populated[at:at+32] = bytes(32)
                encoded = name.encode("utf-16-le")
                populated[at:at+len(encoded)] = encoded
                populated[at+28:at+32] = bytes((machine, 0, 0, index))
            first = tmp / "initial.bin"
            first.write_bytes(wire.frame(4, struct.pack("!Ih", 123, 1)) +
                              b"".join(wire.frame(6, part) for part in fragments(initial)))
            second = tmp / "players.bin"
            second.write_bytes(b"".join(wire.frame(6, part) for part in fragments(populated)))
            lone = bytearray(initial)   # C8: a dedicated server's roster, this console alone (DCE, machine 1)
            struct.pack_into("<H", lone, wire.PLAYER_COUNT_OFFSET, 1)
            lone[wire.PLAYER_OFFSET:wire.PLAYER_OFFSET+32] = populated[wire.PLAYER_OFFSET:wire.PLAYER_OFFSET+32]
            third = tmp / "lone.bin"
            third.write_bytes(b"".join(wire.frame(6, part) for part in fragments(lone)))
            sources = ["tests/opence_lobby_test.c", "src/menu.c", "src/lang.c", "src/controls.c", "src/map.c",
                       "src/net/menu_net.c", "src/net/pubaddr.c", "tests/net_aux_stub.c", "tests/directory_runtime_mock.c", "src/net/opence_lobby.c",
                       "src/net/opence_session.c", "src/net/opence_content.c"]
            if probe:
                sources[0] = "tests/opence_probe_clock_test.c" if clock else "tests/opence_probe_lobby_test.c"
                sources += ["src/net/opence_world.c", "src/net/opence_player_state.c", "src/net/opence_distributed.c", "src/net/dce_compact.c", "src/net/opence_clock.c"]
            include = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"]),
                                ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
                with self.subTest(mode=mode):
                    if mode == "sanitize":
                        host_cc.skip_unless_posix(self, CC)   # weak default of menu_net_crossplay: ELF semantics (the MSVC linker rejects two defaults)
                    exe = tmp / (mode + ".exe")
                    subprocess.run([host_cc.cc_for(flags, CC, posix=mode == "sanitize"), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-Wundef",
                                    "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1", "-DDCE_OPENCE_WORLD_PROBE="+str(int(probe)), *flags,
                                    "-I", str(ROOT / "src"), "-I", str(include),
                                    *(str(ROOT / s) for s in sources), "-lm", "-o", str(exe)],
                                   check=True, timeout=90)
                    result = host_cc.run([str(exe), str(first), str(second), *([str(third)] if probe and not clock else [])], capture_output=True, text=True, timeout=20)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    expected = "opence_probe_clock: 0 failures" if clock else "opence_probe_lobby: 0 failures" if probe else "opence_lobby: 0 failures"
                    self.assertIn(expected, result.stdout)
                    print(mode, result.stdout.strip())

    def test_actual_menu_lifecycle_and_no_game_readiness(self):
        self.lifecycle()

    def test_private_probe_load_ack_retry_cancel_and_transition(self):
        self.lifecycle(probe=True)

    def test_private_probe_actual_session_packet20_clock_observation(self):
        self.lifecycle(probe=True, clock=True)

    def test_native_menu_draw_pending_and_bounds(self):
        from tests.test_mp_lobby import MpLobbyHost
        MpLobbyHost().run_lobby(["-DDCE_OPENCE=1"], draw=True)

    def test_dc_mode_in_native_enabled_menu(self):
        from tests.test_mp_lobby import MpLobbyHost
        MpLobbyHost().run_lobby(["-DDCE_OPENCE=1"])


if __name__ == "__main__":
    unittest.main()
