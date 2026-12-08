"""Production generic queue/content/codec tests; no runtime or host acceptance."""
import os
from tests.opence_path import config_value
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests.opence_path import pinned_opence
from tests.test_opence_hit import native_oracle, REVISION
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def build(folder, mode, flags):
    exe = folder / (mode + ".exe")
    subprocess.run([host_cc.cc_for(flags, CC), "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-DDCE_MULTIPLAYER=1", "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                    *(str(ROOT / name) for name in (
                        "tests/opence_reports_test.c", "src/net/opence_reports.c",
                        "src/net/opence_content.c", "src/net/opence_session.c", "src/net/opence_distributed.c", "src/net/dce_compact.c")),
                    "-lm", "-o", str(exe)], capture_output=True, text=True, check=True, timeout=90)
    return exe


class NativeReports(unittest.TestCase):
    def test_queue_binding_backpressure_and_life_independence(self):
        if not CC:
            self.skipTest("requires host C compiler")
        with tempfile.TemporaryDirectory(prefix="opence-reports-") as tmp:
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"]),
                                ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
                with self.subTest(mode=mode):
                    host_cc.skip_unless_sanitizer(self, flags, CC)
                    try:
                        exe = build(Path(tmp), mode, flags)
                    except subprocess.CalledProcessError as error:
                        self.fail(error.stdout + error.stderr)
                    run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("opence_reports: 0 failures", run.stdout)
                    print(mode, run.stdout.strip())

    def test_pinned_native_constructor_wire_and_owner_rebind(self):
        source = pinned_opence()
        if not CC or not source:
            self.skipTest("requires host compiler and pinned OpenCE source")
        with tempfile.TemporaryDirectory(prefix="opence-reports-oracle-") as tmp:
            tmp = Path(tmp)
            native = tmp / "native.c"
            native.write_text(native_oracle(source), encoding="utf-8")
            exe = tmp / "native.exe"
            subprocess.run([CC, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
                            str(native), "-lm", "-o", str(exe)], check=True, timeout=60)
            wanted = subprocess.check_output([str(exe)], timeout=30)
            actual = subprocess.check_output([str(build(tmp, "adapter", [])), "--wire"], timeout=30)
            self.assertEqual(len(actual), 108)
            self.assertEqual(actual, wanted)
            # Verify the exact native original-player/rebind tail independently
            # of queue code; the full host hit validation precedes this tail.
            damage = subprocess.check_output(["git", "-C", source, "show", REVISION +
                ":port/linux/game/network_damage.c"], text=True, timeout=30)
            start = damage.index("\tdamage->owner_player_index = DATUM_INDEX_NEW(player_index, player->identifier);")
            end = damage.index("\n}", start)
            tail = damage[start:end]
            harness = r'''
#include <stdint.h>
struct player_datum {int identifier,team_index;};
struct damage_data {int32_t owner_player_index,owner_object_index;short owner_team_index;};
#define TRUE 1
#define DATUM_INDEX_NEW(index,salt) ((int32_t)(((uint32_t)(salt)<<16)|(uint16_t)(index)))
static int32_t living;
static int32_t distributed_living_unit(const struct player_datum *p){(void)p;return living;}
static int distributed_object_is_players(int p,int32_t unit,int32_t owner){(void)p;return owner==unit && unit!=-1;}
static int finish(struct damage_data *damage,int player_index,const struct player_datum *player){
    int32_t unit_index;
TAIL
}
int main(void){
    struct player_datum p={0x1111,1};struct damage_data d={0,0x1230001,0};
    living=0x2340002;
    if(!finish(&d,17,&p)||d.owner_player_index!=0x11110011||d.owner_team_index!=1||d.owner_object_index!=living)return 1;
    living=-1;d.owner_object_index=0x1230001;
    if(!finish(&d,17,&p)||d.owner_object_index!=-1||d.owner_player_index!=0x11110011)return 2;
    return 0;
}
'''.replace("TAIL", tail)
            native.write_text(harness, encoding="utf-8")
            subprocess.run([CC, "-std=gnu11", "-Wall", "-Wextra", "-Werror", str(native),
                            "-lm", "-o", str(exe)], check=True, timeout=60)
            subprocess.run([str(exe)], check=True, timeout=10)
            predicate = damage[damage.index("if (distributed_player_is_local(damage->owner_player_index)"):]
            predicate = predicate[:predicate.index("\n\t\t{")]
            self.assertIn("damage_report_count < MAXIMUM_HIT_REPORTS_PER_TICK", predicate)
            self.assertNotIn("distributed_living_unit", predicate)
            print("native original-player constructor/wire/rebind oracle PASS")


if __name__ == "__main__":
    unittest.main()
