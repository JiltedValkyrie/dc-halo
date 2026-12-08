"""Private native world-probe boundaries; no live gameplay claims."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT=Path(__file__).resolve().parents[1]
CC=shutil.which(os.environ.get('CC','gcc'))

class NativeWorld(unittest.TestCase):
    def fixture(self,flags=()):
        if not CC:self.skipTest('needs host C compiler')
        host_cc.skip_unless_sanitizer(self,flags,CC)
        with tempfile.TemporaryDirectory() as tmp:
            exe=Path(tmp)/'world.exe'
            subprocess.run([host_cc.cc_for(flags, CC),'-std=gnu11','-O2','-Wall','-Wextra','-Werror',*flags,'-isystem',str(ROOT/'third_party/SH4DER-PVR/third_party/sh4zam/include'),'-I',str(ROOT/'src'),
                *(str(ROOT/p) for p in ('src/net/opence_world.c','src/net/opence_player_state.c','src/net/opence_distributed.c','src/net/dce_compact.c','tests/opence_world_test.c')),
                '-lm','-o',str(exe)],check=True,timeout=60)
            run=subprocess.run([str(exe)],capture_output=True,text=True,timeout=30)
            self.assertEqual(run.returncode,0,run.stdout+run.stderr)
            self.assertIn('opence_world: 0 failures',run.stdout)
            print(run.stdout.strip())
    def test_actual_constructor_seam_and_salted_lifecycles(self):self.fixture()
    def test_fast_math(self):self.fixture(['-ffast-math'])
    def test_sanitizers(self):self.fixture(['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer'])
    def test_postgame_drains_only_scores(self):self.fixture(['-DDCE_CHUPATHINGY_POC=1'])
    def test_postgame_scores_sanitizers(self):self.fixture(['-DDCE_CHUPATHINGY_POC=1','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer'])
    def test_private_probe_gate_and_real_loader_boundary(self):
        mk=(ROOT/'mk/mp.mk').read_text()
        self.assertIn('MP_OPENCE_WORLD_PROBE ?= 0',mk)
        self.assertIn('MP_OPENCE_WORLD_PROBE requires MP_OPENCE=1',mk)
        self.assertIn('$(MP_OPENCE) $(MP_OPENCE_WORLD_PROBE)',mk)
        self.assertIn('#define OPENCE_CONTENT_GAME_CAPABILITIES 0u',(ROOT/'src/net/opence_content.h').read_text())
        level=(ROOT/'src/level.c').read_text()
        self.assertLess(level.index('load_phase("viewmodel/fx")'),level.index('mp_mode==3 ? mp_native_wait_loaded()'))
        cleanup=level[level.index('cleanup:\n'):level.index('int level_view(',level.index('cleanup:\n'))]
        self.assertLess(cleanup.index('mp_native_unload()'),cleanup.index('unload_assets()'))
        probe=level[level.index('static int mp_native_frame(void) {'):level.index('static void mp_native_unload(void) {')]
        self.assertNotIn('gameplay_update',probe)
        self.assertNotIn('opence_control_complete',probe)
        self.assertIn('GAMEPLAY IS INCOMPLETE',probe)

if __name__=='__main__':unittest.main()
