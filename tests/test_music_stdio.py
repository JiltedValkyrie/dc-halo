"""Production open helper order, failure cleanup and actual ring fread geometry.

Host tests do not establish GD-ROM command count or live audio timing. Newlib's
unbuffered caller-buffer path and KOS iso_read are separately source-qualified.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
CC=shutil.which(os.environ.get('CC','gcc')) or shutil.which('cc')

@unittest.skipUnless(CC,'host C compiler unavailable')
class MusicStdio(unittest.TestCase):
    def test_open_and_read_geometry(self):
        source=(ROOT/'src/audio.c').read_text()
        match=re.search(r'(?ms)^static FILE \*music_fopen\([^\n]*\) \{.*?^\}',source)
        self.assertIsNotNone(match)
        with tempfile.TemporaryDirectory() as temp:
            out=Path(temp)
            (out/'music_fopen.inc').write_text(match.group()+'\n')
            for readahead in (0,1):
                exe=out/f'music-stdio-{readahead}'
                subprocess.run([CC,'-std=gnu17','-O2','-Wall','-Wextra','-Werror',
                    f'-DMUSIC_READAHEAD={readahead}','-I',str(ROOT/'src'),'-I',str(out),
                    str(ROOT/'tests/music_stdio_test.c'),'-o',str(exe)],check=True)
                fixture=str(out/'fixture.dcm')
                result=subprocess.run([str(exe),fixture],capture_output=True,text=True)
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)
                # the one open the harness forces to fail prints its AUDIO line (#461, src/audio.c music_fopen): the path is checked, the errno is not; then the ok line, no other output
                lines=result.stdout.splitlines()
                self.assertEqual(len(lines),2,result.stdout)
                self.assertTrue(lines[0].startswith(f'AUDIO: fopen {fixture} failed, errno '),result.stdout)
                self.assertEqual(lines[1].strip(),'music stdio ok')
