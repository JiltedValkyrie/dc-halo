"""Actual prediction history/reconciliation and pinned native algorithm oracle."""
import hashlib
import os
from tests.opence_path import config_value
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc
from tests.opence_path import pinned_opence

ROOT = Path(__file__).resolve().parents[1]
REVISION = "899219cc0a14b03bc12f0517a1e9ee4c37158af8"
CC = shutil.which(os.environ.get("CC", "gcc"))


def compile_run(source, directory, mode, flags):
    include = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
    exe = directory / (mode + ".exe")
    subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-I", str(ROOT / "src"), "-I", str(include), str(source),
                    str(ROOT / "src/net/opence_prediction.c"),
                    str(ROOT / "src/net/opence_distributed.c"), str(ROOT / "src/net/dce_compact.c"), "-lm", "-o", str(exe)],
                   check=True, timeout=90)
    run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
    if run.returncode:
        raise AssertionError(run.stdout + run.stderr)
    print(mode, run.stdout.strip())
    return run.stdout


class NativePrediction(unittest.TestCase):
    def test_actual_history_reconciliation_and_send(self):
        if not CC:
            self.skipTest("requires host C compiler")
        with tempfile.TemporaryDirectory(prefix="opence-prediction-") as tmp:
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"]),
                                ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
                with self.subTest(mode=mode):
                    host_cc.skip_unless_sanitizer(self, flags, CC)
                    self.assertIn("opence_prediction: 0 failures", compile_run(
                        ROOT / "tests/opence_prediction_test.c", Path(tmp), mode, flags))

    def test_pinned_native_reconciliation_and_quantization(self):
        pinned = pinned_opence()
        if not CC or not pinned:
            self.skipTest("requires host compiler and pinned OpenCE source")
        root = Path(pinned)
        raw = subprocess.run(["git", "-C", str(root), "show", REVISION +
                              ":port/linux/game/network_distributed.c"],
                             capture_output=True, check=True, timeout=30).stdout
        native = raw.decode("utf-8")
        start = native.index("static void distributed_correct_own_unit(\n")
        end = native.index("\n/* (a client) its own players' units, to the host */", start)
        correction = native[start:end]
        start = native.index("void distributed_vector_pack(\n")
        end = native.index("\nvoid distributed_vector_unpack(\n", start)
        packing = native[start:end]
        harness = r'''
#include "net/opence_prediction.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
typedef float real;
typedef unsigned short word;
typedef struct {float x,y,z;} real_point3d;
typedef struct {float i,j,k;} real_vector3d;
struct distributed_vector {short i,j,k;};
struct player_datum {short local_player_index;};
struct distributed_unit_state {real_point3d position;unsigned flags;short predicted_time;};
struct object_datum {struct {real_point3d position,bounding_sphere_center;} object;};
struct distributed_own_position {long time,unit_index,elevator_index;real_point3d position;};
#define NONE -1
#define MAXIMUM_LOCAL_PLAYERS 1
#define OWN_POSITION_TICKS 64
#define LOCAL_CORRECTION_TOLERANCE 3.0f
#define ELEVATOR_PHASE_TOLERANCE 4.0f
#define _distributed_unit_predicted_bit 7
#define TEST_FLAG(f,b) ((f)&(1u<<(b)))
static struct distributed_own_position distributed_own_positions[1][64];
static float distributed_own_round_trip;
static long now,elevator;
static int native_calls,local_calls;
static real_point3d native_requested;
static opence_prediction_pose_t local_requested;
static struct object_datum object;
static struct object_datum *object_get(long id){(void)id;return &object;}
static int network_coop_active(void){return 0;}
static long scenario_leaf_index_from_point(const real_point3d *p){(void)p;return 0;}
static long game_time_get(void){return now;}
static long distributed_supported_elevator(long id){(void)id;return elevator;}
static void distributed_note_own_round_trip(long t){(void)t;}
/* Test reconciliation moves only75% toward request; verifies history shifts
 * by ACTUAL resulting displacement, not requested error. This is a seam stub,
 * not a test of native object/collision reconciliation itself. */
static void distributed_apply_state(long id,const struct distributed_unit_state *state,
    const real_point3d *p,float tolerance,float blend,float speed,float fall) {
    (void)id;(void)state;(void)blend;(void)speed;(void)fall;
    float x=p->x-object.object.position.x,y=p->y-object.object.position.y,z=p->z-object.object.position.z;
    if(x*x+y*y+z*z<=tolerance*tolerance)return;
    native_calls++;native_requested=*p;
    object.object.position.x+=x*.75f;object.object.position.y+=y*.75f;object.object.position.z+=z*.75f;
}
/* NATIVE_CORRECTION */
/* NATIVE_PACKING */
static int apply(void *v,const opence_prediction_pose_t *p,float after[3]) {
    const float *before=v;local_calls++;local_requested=*p;
    for(unsigned i=0;i<3;i++)after[i]=before[i]+(p->position[i]-before[i])*.75f;
    return 1;
}
static uint32_t seed=42;
static uint32_t random32(void){seed=seed*1664525u+1013904223u;return seed;}
static float scalar(void){return (float)((int)(random32()%81)-40)*.25f;}
int main(void){
    struct player_datum player={0};
    for(unsigned n=0;n<20000;n++){
        opence_prediction_t s;opence_prediction_reset(&s);
        opence_unit_state_t u={0};u.unit_id=0x12340001;u.vehicle_id=-1;
        u.flags=OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED|((n%3)?OPENCE_UNIT_PREDICTED:0);
        u.forward[0]=32767;u.up[2]=32767;
        now=n%2?2147483600L:(65500+(long)n);elevator=n%2?0x12340002:-1;
        const long echo=now-(long)(random32()%100);
        u.predicted_tick=(int16_t)(uint16_t)echo;
        distributed_own_round_trip=s.round_trip=(n%7)?(float)(random32()%90):0;
        for(unsigned i=0;i<64;i++){
            long t=now-(long)((now-(long)i)&63);
            int32_t id=i%7?u.unit_id:0x23450002;
            float p[3]={scalar(),scalar(),scalar()};
            s.history[i].tick=(int32_t)t;s.history[i].unit=id;s.history[i].generation=1;
            s.history[i].elevator=(i%3)?0x12340002:-1;memcpy(s.history[i].position,p,12);
            struct distributed_own_position *o=&distributed_own_positions[0][i];
            o->time=t;o->unit_index=id;o->elevator_index=s.history[i].elevator;memcpy(&o->position,p,12);
        }
        float current[3]={scalar(),scalar(),scalar()};
        memcpy(&object.object.position,current,12);
        for(unsigned i=0;i<3;i++)u.position[i]=scalar();
        struct distributed_unit_state state;memcpy(&state.position,u.position,12);
        state.flags=u.flags;state.predicted_time=u.predicted_tick;
        native_calls=local_calls=0;
        distributed_correct_own_unit(&player,u.unit_id,&state);
        int result=opence_prediction_correct(&s,(int32_t)now,&u,1,current,(int32_t)elevator,apply,current);
        if(result<0 || local_calls!=native_calls || fabsf(s.round_trip-distributed_own_round_trip)>.0001f)return 1;
        if(local_calls && memcmp(local_requested.position,&native_requested,12))return 2;
        for(unsigned i=0;i<64;i++)if(memcmp(s.history[i].position,&distributed_own_positions[0][i].position,12))return 3;
        real_vector3d vector={scalar()*10000,scalar()*10000,scalar()*10000};
        struct distributed_vector want;int16_t got[3];float packed_input[3]={vector.i,vector.j,vector.k};
        float scale=(n%2)?1024:32767;
        distributed_vector_pack(&vector,scale,&want);
        if(!opence_prediction_pack(got,packed_input,scale)||memcmp(got,&want,6))return 4;
    }
    puts("native prediction oracle: 20000 reconciliation and quantization cases");return 0;
}
'''.replace("/* NATIVE_CORRECTION */", correction).replace("/* NATIVE_PACKING */", packing)
        with tempfile.TemporaryDirectory(prefix="opence-prediction-oracle-") as tmp:
            source = Path(tmp) / "oracle.c"
            source.write_text(harness, encoding="utf-8")
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"])):
                self.assertIn("20000 reconciliation", compile_run(source, Path(tmp), mode, flags))
        print("native prediction source sha256", hashlib.sha256(raw).hexdigest())


if __name__ == "__main__":
    unittest.main()
