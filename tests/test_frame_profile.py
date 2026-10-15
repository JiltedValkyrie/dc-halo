import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class FrameProfileTests(unittest.TestCase):
    def test_exclusive_nested_work_and_unclamped_stall(self):
        gcc = shutil.which(os.environ.get('CC', 'gcc'))
        if not gcc:
            self.skipTest('host gcc unavailable')
        source = r'''
#include <assert.h>
#include <math.h>
#include "frame_profile.h"
int main(void) {
    frame_profile_t p = {0};
    frame_profile_finish(&p, 100);
    unsigned old=frame_profile_enter(&p, FP_MODELS, 100100);
    unsigned nested=frame_profile_enter(&p, FP_ANIMATION, 200100);
    frame_profile_enter(&p,nested,250100);
    frame_profile_enter(&p,old,300100);
    frame_profile_enter(&p,FP_WAIT,400100);
    frame_profile_finish(&p,500100);
    assert(p.valid && p.frame_ms==500 && p.worst_ms==500);
    assert(p.mean[FP_MODELS]==150 && p.mean[FP_ANIMATION]==50);
    assert(p.mean[FP_UPDATE]==200 && p.mean[FP_WAIT]==100);
    double total=0; for(unsigned i=0;i<FP_JOBS;i++) total+=p.mean[i];
    assert(total==p.frame_ms);
    frame_profile_finish(&p,2500100);
    assert(p.frame_ms==2000 && p.worst_ms==2000); /* loading not clamped away */
    assert(p.mean[FP_MODELS]==0 && p.mean[FP_UPDATE]==2000);
    /* hitch capture: a >100 ms frame keeps its buckets; a 90 ms frame does not */
    frame_profile_t h = {0};
    frame_profile_finish(&h, 100);
    frame_profile_enter(&h, FP_AI, 40100);
    frame_profile_finish(&h, 90100);
    assert(h.hitches==0 && !h.hitch_new);
    frame_profile_enter(&h, FP_AI, 140100);
    frame_profile_finish(&h, 290100);
    assert(h.hitches==1 && h.hitch_new && h.hitch_total==200000);
    assert(h.hitch_us[FP_AI]==150000 && h.hitch_us[FP_UPDATE]==50000);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            c = Path(tmp) / 'profile.c'
            exe = Path(tmp) / 'profile.exe'
            c.write_text(source)
            subprocess.run([gcc, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(ROOT / 'src'), str(c), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
