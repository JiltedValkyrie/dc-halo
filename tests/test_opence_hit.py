"""Actual production hit adapter, synthetic collision/content fixtures only."""
import os
from tests.opence_path import config_value
from pathlib import Path
import shutil
import re
import subprocess
import tempfile
import unittest
from tests import host_cc
from tests.opence_path import pinned_opence

ROOT=Path(__file__).resolve().parents[1]
REVISION='899219cc0a14b03bc12f0517a1e9ee4c37158af8'

def native_item(text, name, kind):
    if kind=='struct': pattern=r'(?ms)^struct '+name+r'\s*\{.*?^\};'
    else: pattern=r'(?ms)^(?:static )?[^;{}\n]+\b'+name+r'\([^;{}]*\)\s*\n\{.*?^\}\n'
    items=re.findall(pattern,text)
    if len(items)!=1: raise ValueError('native source declaration missing: '+name)
    return re.sub(r'\blong\b','int32_t',re.sub(r'\bunsigned long\b','uint32_t',items[0]))

def native_oracle(source):
    def read(path): return subprocess.check_output(['git','-C',str(source),'show',REVISION+':'+path],text=True)
    damage=read('port/linux/game/network_damage.c')
    data=read('source/objects/damage.h')
    constructors=read('source/objects/damage.c')
    distributed=read('port/linux/game/network_distributed.c')
    prefix='''#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t byte, boolean;
typedef float real;
typedef struct { float x,y,z; } real_point3d, real_vector3d;
struct location { short cluster_index; };
#define NONE (-1)
#define NO_PLAYER 255
#define DATUM_INDEX_TO_ABSOLUTE_INDEX(x) ((uint16_t)(x))
#define csmemset memset
'''
    suffix='''
_Static_assert(sizeof(struct distributed_hit_report)==108,"native report wire size");
int main(void) {
    struct damage_data d;
    struct distributed_hit_report r;
    damage_data_new(&d,0x9010000);
    d.flags=8; d.owner_player_index=0x11110011; d.owner_object_index=0x1230001;
    d.owner_team_index=-1; d.origin=(real_point3d){4,2,3}; d.epicenter=d.origin;
    d.direction=(real_vector3d){1,0,0}; d.scale=0.75f;
    memset(&r,0,sizeof r); r.object_index=0x4560002;
    distributed_damage_from_data(&d,&r.damage);
    r.target_position=(real_point3d){5,6,7}; r.object_normal=(real_vector3d){-1,0,0};
    r.node_index=r.region_index=r.material_index=-1; r.has_normal=1; r.host_time=100;
    return fwrite(&r,1,sizeof r,stdout)==sizeof r?0:1;
}
'''
    return prefix+native_item(data,'damage_data','struct')+'\n'+native_item(damage,'distributed_damage','struct')+'\n'+\
        native_item(damage,'distributed_hit_report','struct')+'\n'+\
        native_item(distributed,'distributed_player_to_byte','function')+'\n'+\
        native_item(constructors,'damage_data_new','function')+'\n'+\
        native_item(damage,'distributed_damage_from_data','function')+suffix

class NativeHitAdapter(unittest.TestCase):
    def fixture(self, mode):
        cc=shutil.which(os.environ.get('CC','gcc'))
        self.assertIsNotNone(cc, 'host C compiler required')
        flags=[]
        if mode=='fast': flags=['-ffast-math','-ffp-contract=fast']
        if mode=='sanitized': flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer']
        host_cc.skip_unless_sanitizer(self,flags,cc)
        keep=os.environ.get('OPENCE_HIT_TEST_OUTPUT')
        with tempfile.TemporaryDirectory(prefix='opence-hit-',dir=keep) as tmp:
            exe=Path(tmp)/'hit.exe'
            cmd=[host_cc.cc_for(flags, cc),'-std=gnu11','-O2','-Wall','-Wextra','-Werror',*flags,'-DDCE_MULTIPLAYER=1',
                 '-isystem',str(ROOT/'third_party/SH4DER-PVR/third_party/sh4zam/include'),'-I',str(ROOT/'src'),*(str(ROOT/p) for p in (
                    'src/net/opence_hit.c','src/net/opence_content.c','src/net/opence_session.c',
                    'src/net/opence_distributed.c','src/net/dce_compact.c','tests/opence_hit_test.c')),
                 '-lm','-o',str(exe)]
            build=subprocess.run(cmd,cwd=ROOT,capture_output=True,text=True,timeout=90)
            if keep: (Path(keep)/(mode+'-build.log')).write_text(build.stdout+build.stderr)
            self.assertEqual(build.returncode,0,build.stdout+build.stderr)
            run=subprocess.run([str(exe)],cwd=ROOT,capture_output=True,text=True,timeout=30)
            if keep: (Path(keep)/(mode+'-run.log')).write_text(run.stdout+run.stderr)
            self.assertEqual(run.returncode,0,run.stdout+run.stderr)
            self.assertIn('opence_hit: 0 failures',run.stdout)
            print(mode,run.stdout.strip())
    def test_actual_adapter_strict(self): self.fixture('strict')
    def test_actual_adapter_fast_math(self): self.fixture('fast')
    def test_actual_adapter_sanitized(self): self.fixture('sanitized')
    def test_pinned_native_constructor_and_wire_oracle(self):
        source=pinned_opence()
        if not source: self.skipTest('OPENCE_SOURCE needed for pinned native oracle')
        cc=shutil.which(os.environ.get('CC','gcc'))
        self.assertIsNotNone(cc)
        keep=os.environ.get('OPENCE_HIT_TEST_OUTPUT')
        with tempfile.TemporaryDirectory(prefix='opence-hit-oracle-',dir=keep) as tmp:
            tmp=Path(tmp); native=tmp/'native.c'; native.write_text(native_oracle(source))
            if keep: (Path(keep)/'native-source-oracle.c').write_text(native.read_text())
            oracle=tmp/'native.exe'
            subprocess.run([cc,'-std=gnu11','-O2','-Wall','-Wextra','-Werror',str(native),'-o',str(oracle)],check=True,timeout=60)
            adapter=tmp/'adapter.exe'
            subprocess.run([cc,'-std=gnu11','-O2','-Wall','-Wextra','-Werror','-DDCE_MULTIPLAYER=1','-isystem',str(ROOT/'third_party/SH4DER-PVR/third_party/sh4zam/include'),'-I',str(ROOT/'src'),
                *(str(ROOT/p) for p in ('src/net/opence_hit.c','src/net/opence_content.c','src/net/opence_session.c',
                   'src/net/opence_distributed.c','src/net/dce_compact.c','tests/opence_hit_test.c')),'-lm','-o',str(adapter)],check=True,timeout=60)
            actual=subprocess.check_output([str(adapter),'--wire'],timeout=30)
            expected=subprocess.check_output([str(oracle)],timeout=30)
            self.assertEqual(len(actual),108); self.assertEqual(actual,expected)
            if keep:
                (Path(keep)/'native-oracle-entry.bin').write_bytes(expected)
                (Path(keep)/'actual-adapter-entry.bin').write_bytes(actual)

if __name__=='__main__': unittest.main()
