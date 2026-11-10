"""Unlinked packet20/clock checks; optional complete pinned native codec oracle.

Set OPENCE_SOURCE for independent source oracle, TMPDIR/TEMP to owned scratch.
Oracle compiles original algorithms/tables, adapting native long/__int64 spelling
to fixed width and MS ui64 literals to ULL on hosts. No sockets/assets/game.
"""
import hashlib
import json
import os
from tests.opence_path import config_value
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
from tools.net.build_opence_reference import UNITS, HEADERS, SHIM, _struct
from tests.test_opence_distributed import REVISION
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def width(text):
    for before, after in ((r"\bunsigned __int64\b", "uint64_t"), (r"\b__int64\b", "int64_t"),
                          (r"\bunsigned long\b", "uint32_t"), (r"\blong\b", "int32_t")):
        text = re.sub(before, after, text)
    return re.sub(r"(?i)\b(0x[0-9a-f]+)ui64\b", r"\1ULL", text)


ORACLE = r'''
#include "cseries.h"
#include "bungie_net/common/message_header.h"
#include "networking/network_messages.h"
#include "net/opence_clock.h"
char temporary[4096];
char *csprintf(char *out,const char *fmt,...) {
    va_list ap;va_start(ap,fmt);vsnprintf(out,4096,fmt,ap);va_end(ap);return out;
}
void error(int32_t level,const char *fmt,...) {(void)level;(void)fmt;}
uint32_t system_milliseconds(void) {return 1;}
/* Layout extracted from native manager; opaque action only substitutes its
 * 32-byte ABI, which packet table independently encodes as6longs/3shorts/2pad. */
struct player_action {uint32_t words[8];};
#define MAXIMUM_NUMBER_OF_PLAYERS 128
UPDATE_STRUCT
_Static_assert(sizeof(struct message_server_game_update)==4112,"update ABI");
_Static_assert(offsetof(struct message_server_game_update,player_actions)==16,"action ABI");
struct network_game_client {uint32_t next_update_number;};
static boolean network_game_client_late_join_clock_pending;
static int32_t tick;
#define TICKS_PER_SECOND 30
static int32_t game_time_get(void) {return tick;}
static void game_time_set_distributed(int32_t value) {tick=value;}
HANDLER
int main(int argc,char **argv) {
    if(argc!=2) return 2;
    FILE *f=fopen(argv[1],"wb");if(!f)return 3;
    initialize_network_game_packets();
    for(unsigned count=0;count<=128;count++) {
        struct message_server_game_update v;
        memset(&v,0x95,sizeof v);
        v.update_number=0xfedcba98; v.random_seed=INT32_MIN+0x1234567;
        v.game_time=0x12345678; v.local_player_count=(short)count;
        word *p=create_network_game_message(_message_server_game_update,&v,sizeof v);
        if(!p)return 4;
        size_t n=GET_MESSAGE_SIZE(*p);
        if(n!=17+30*count)return 5;
        byte_swap_message_header(p,_byte_order_network);
        opence_clock_update_t parsed;
        if(!opence_clock_decode(&parsed,(byte *)p,n) || parsed.action_count!=count ||
           parsed.update_number!=v.update_number || parsed.random_seed!=v.random_seed ||
           parsed.game_time!=v.game_time)return 6;
        fputc((int)(n&255),f);fputc((int)(n>>8),f);fwrite(p,1,n,f);
        /* Unchanged native decoder roundtrip establishes count/endian and pad
         * omission independently; it mutates encoded bytes during swapping. */
        struct message_server_game_update decoded={0};
        short size=(short)(n-2),type=_message_server_game_update,version=1;
        if(!decode_network_game_message(&decoded,(byte *)p+2,&size,&type,&version,4) ||
           decoded.update_number!=v.update_number || decoded.game_time!=v.game_time ||
           decoded.local_player_count!=count ||
           memcmp(decoded.player_actions,v.player_actions,count?30:0))return 7;
        /* Native create_network_game_message returns its borrowed static buffer. */
    }
    fclose(f);
    unsigned checks=0;
    const int32_t hosts[]={INT32_MIN,-1,0,1,99,100,101,129,130,131,1000,0x3fffffff,0x40000000,INT32_MAX};
    const uint32_t updates[]={0,1,0xfffffffe,0xffffffff,2,0,0x80000000};
    for(unsigned pending=0;pending<2;pending++)for(unsigned current=0;current<=100;current+=100)
    for(unsigned h=0;h<sizeof hosts/sizeof *hosts;h++)for(unsigned u=0;u<sizeof updates/sizeof *updates;u++) {
        struct network_game_client client={0};
        struct message_server_game_update v={0};v.game_time=hosts[h];v.update_number=updates[u];
        network_game_client_late_join_clock_pending=(boolean)pending;tick=(int32_t)current;
        if(!network_game_client_handle_game_update(&client,&v))return 8;
        opence_clock_t s={0};s.active=1;s.pending=(uint8_t)pending;
        opence_clock_update_t update={updates[u],0,hosts[h],0};uint32_t target=0xdeadbeef;
        opence_clock_decision_t d=opence_clock_observe(&s,current,&update,&target);
        if(s.next_update_number!=client.next_update_number || s.pending!=network_game_client_late_join_clock_pending ||
           (d==OPENCE_CLOCK_CORRECT ? target:(uint32_t)current)!=(uint32_t)tick ||
           (d==OPENCE_CLOCK_HOLD)!=(s.pending!=0)) return 9;
        checks++;
    }
    printf("native clock oracle:129 codec records / %u handler cases\n",checks);
    return 0;
}
'''


class NativeClock(unittest.TestCase):
    def compile_harness(self, tmp, mode, flags):
        exe = tmp / (mode + ".exe")
        subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                        "-I", str(ROOT / "src"), str(ROOT / "tests/opence_clock_test.c"),
                        str(ROOT / "src/net/opence_clock.c"), "-o", str(exe)], check=True, timeout=60)
        return exe

    def run_harness(self, exe, *args):
        run = subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("opence_clock: 0 failures", run.stdout)
        print(exe.stem, run.stdout.strip())

    def test_wire_clock_strict_fast_sanitizer(self):
        if not CC:
            self.skipTest("requires host C compiler")
        with tempfile.TemporaryDirectory(prefix="opence-clock-") as tmp:
            tmp = Path(tmp)
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"]),
                                ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
                with self.subTest(mode=mode):
                    host_cc.skip_unless_sanitizer(self, flags, CC)
                    self.run_harness(self.compile_harness(tmp, mode, flags))

    def test_complete_pinned_native_codec_and_handler(self):
        if not CC or not config_value("OPENCE_SOURCE"):
            self.skipTest("requires host C compiler and pinned OpenCE source")
        source = Path(config_value("OPENCE_SOURCE"))
        if source.name == "source":
            source = source.parent
        with tempfile.TemporaryDirectory(prefix="opence-clock-oracle-") as tmp:
            tmp = Path(tmp)
            names = UNITS + HEADERS + ["source/networking/network_client_manager.c"]
            texts, hashes = {}, {}
            for name in names:
                data = subprocess.run(["git", "-C", str(source), "show", REVISION + ":" + name],
                                      check=True, capture_output=True, timeout=30).stdout
                texts[name] = data.decode("utf-8")
                hashes[name] = hashlib.sha256(data).hexdigest()
                target = tmp / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(width(texts[name]), encoding="utf-8")
            shim = tmp / "shim"
            (shim / "cseries").mkdir(parents=True)
            (shim / "cseries.h").write_text(width(SHIM) + "\n#define _vsnprintf vsnprintf\n", encoding="utf-8")
            for name in ("cseries.h", "errors.h"):
                (shim / "cseries" / name).write_text('#include "../cseries.h"\n')
            manager = texts["source/networking/network_client_manager.c"]
            found = re.findall(r"(?ms)^boolean network_game_client_handle_game_update\([^;{}]*\)\s*\n\{.*?^\}\n", manager)
            self.assertEqual(len(found), 1)
            oracle = ORACLE.replace("UPDATE_STRUCT", width(_struct(manager, "message_server_game_update")))
            oracle = oracle.replace("HANDLER", width(found[0]))
            (tmp / "oracle.c").write_text(oracle, encoding="utf-8")
            exe = tmp / "oracle.exe"
            command = [CC, "-std=gnu11", "-O1", "-fshort-wchar", "-include", str(shim / "cseries.h")]
            for include in (shim, tmp / "source", tmp / "source/memory", tmp / "source/bungie_net/common",
                            tmp / "port/linux/include", ROOT / "src"):
                command += ["-I", str(include)]
            command += [str(tmp / name) for name in UNITS]
            command += [str(tmp / "oracle.c"), str(ROOT / "src/net/opence_clock.c"), "-o", str(exe)]
            subprocess.run(command, check=True, timeout=90)
            records = tmp / "native-records.bin"
            run = subprocess.run([str(exe), str(records)], capture_output=True, text=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("129 codec records / 392 handler cases", run.stdout)
            print(run.stdout.strip())
            self.run_harness(self.compile_harness(tmp, "oracle-harness", []), records)
            evidence = os.environ.get("OPENCE_CLOCK_EVIDENCE")
            if evidence:
                destination = Path(evidence)
                destination.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(records, destination / "native-records.bin")
                (destination / "source-manifest.json").write_text(json.dumps({
                    "revision": REVISION, "sha256": hashes,
                    "adaptation": "long/__int64 fixed-width, MS ui64 literals ULL; unchanged codec algorithms/tables",
                    "records_sha256": hashlib.sha256(records.read_bytes()).hexdigest(),
                    "evidence": "compiled_source_codec_and_handler_not_native_game_host",
                }, indent=2) + "\n")


if __name__ == "__main__":
    unittest.main()
