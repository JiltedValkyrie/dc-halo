"""Bounded publisher diagnostics using actual worker with fixture transport seams."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]

class PublisherDiagnostics(unittest.TestCase):
    def test_reply_header_accepts_omitted_or_explicit_diagnostic_flag(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            self.skipTest("host C compiler required")
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            source = out / "header.c"
            source.write_text('#include "net/directory_fetch.h"\n'
                              '_Static_assert(sizeof(directory_http_reply_t)>0,"reply ABI");\n')
            for defines in ([], ["-DSERIAL_VERBOSE=0"], ["-DSERIAL_VERBOSE=1"]):
                with self.subTest(defines=defines):
                    subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wundef",
                                    "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=0", *defines,
                                    "-I" + str(ROOT / "src"), "-fsyntax-only", str(source)],
                                   check=True, capture_output=True)

    def test_failures_success_cap_and_off_identity(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            self.skipTest("host C compiler required")
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            flags = [cc, "-std=c11", "-Os", "-Wall", "-Wextra", "-Werror",
                     "-I"+str(ROOT/"tests/fixtures/directory_kos"), "-I"+str(ROOT/"src")]
            fixture = (ROOT/"tests/directory_publish_test.c").read_text()
            # Extend existing transport seams; production state machine runs unchanged.
            fixture = fixture.replace("clock_ms>=31000", "clock_ms>=stop_ms")
            fixture = fixture.replace("static uint8_t challenge", "static unsigned stop_ms=31000;\nstatic uint8_t challenge")
            fixture = fixture.replace("acks++;return (int)n;", "acks++;return fail_mode==6?-1:(int)n;")
            fixture = fixture.replace("t->expires=trust->now+30;return 1;", "t->expires=trust->now+30;return fail_mode!=5;")
            fixture = fixture.replace("puts_sent++;assert", "reply->diagnostic_http_status=fail_mode==4?400:202;\n    if(fail_mode==4)return DB_ERR_VERIFY;\n    puts_sent++;assert")
            fixture = fixture[:fixture.index("int main(void)")] + r"""
int main(int argc,char **argv) {
    assert(argc==2); fail_mode=(unsigned)(argv[1][0]-'0');
    if(fail_mode==7)stop_ms=310000;
    memcpy(challenge,"DCEDIR1\0",8);challenge[8]=2;
    directory_publish_poll(&info);finish();
    directory_publish_poll(NULL);assert(directory_publish_drained());
    return 0;
}
"""
            # Match ordinary C escape, not two literal backslashes.
            fixture = fixture.replace(r'DCEDIR1\\0', r'DCEDIR1\0')
            (out/"fixture.c").write_text(fixture)
            exe = out/"diagnostic"
            subprocess.run([*flags, "-DSERIAL_VERBOSE=1", str(out/"fixture.c"), str(ROOT/"src/net/directory_publish.c"), "-o", str(exe)], check=True, capture_output=True)
            expected = {0: (7,0,202,1), 1:(1,None,0,0), 2:(2,None,0,0), 3:(3,None,0,0), 4:(5,None,400,0), 5:(6,None,202,0), 6:(7,0,202,1), 7:(7,0,202,1)}
            pattern = re.compile(r"DIRPUB phase=(\d+) error=(\d+) http=(\d+) ticket=(\d+) challenge_rx=(\d+) ack_sent=(\d+) ack_send_fail=(\d+)")
            for sanitize in (False, True):
                if sanitize:
                    host_cc.skip_unless_sanitizer(self, ["-fsanitize=address,undefined"], cc)   # the plain pass above has run
                    subprocess.run([host_cc.cc_for(["-fsanitize"], cc), *flags[1:], "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-DSERIAL_VERBOSE=1", str(out/"fixture.c"), str(ROOT/"src/net/directory_publish.c"), "-o", str(exe)], check=True, capture_output=True)
                for mode,want in expected.items():
                    result = subprocess.run([str(exe),str(mode)],check=True,capture_output=True,text=True)
                    lines = result.stdout.splitlines()
                    # Failed publishes now retry inside the interval (F-HOST-LISTING); the cap still holds.
                    if mode in (4,5):self.assertIn(len(lines),range(2,9))
                    else:self.assertEqual(len(lines),8 if mode==7 else 1 if mode in (1,2,3) else 2)
                    rows=[]
                    for line in lines:
                        match=pattern.fullmatch(line);self.assertIsNotNone(match,line)
                        row=tuple(map(int,match.groups()));rows.append(row)
                        self.assertEqual((row[0],row[2],row[3]),(want[0],want[2],want[3]))
                        self.assertEqual(row[1]==0,want[1]==0)
                        if mode in (4,5):self.assertEqual(row[5],0)
                        if mode==6:self.assertEqual(row[5],0);self.assertGreater(row[6],0)
                    if mode==0:self.assertEqual(rows[-1][5],4)
            # Quiet OFF build carries no diagnostic row (byte pin to parent ended with F-HOST-LISTING).
            obj=out/"off.o"
            subprocess.run([*flags,"-I"+str(ROOT/"src/net"),"-DSERIAL_VERBOSE=0","-c",str(ROOT/"src/net/directory_publish.c"),"-o",str(obj)],check=True,capture_output=True)
            self.assertNotIn(b"DIRPUB",obj.read_bytes())

if __name__ == "__main__": unittest.main()
