"""No-network failure injection for actual TLS fetch diagnostics and OFF identity."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]

class FetchDiagnostics(unittest.TestCase):
    def test_every_reply_consumer_builds_on_one_serial_setting(self):
        mk=(ROOT/"mk/directory.mk").read_text(encoding="utf-8")
        mp=(ROOT/"mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn("kos-cc $(DIRECTORY_CFLAGS) $(MP_FLAGS) -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE) -MMD -MP -c $< -o $@",mk)
        self.assertIn("$(DIRECTORY_SERIAL_OBJS): $(MP_SERIAL_STAMP)",mp)
        self.assertRegex(mp,r"build/mp/menu_net\.o build/mp/mp_data_kos\.o: EXTRA_CFLAGS \+= -DSERIAL_VERBOSE=\$\(MP_SERIAL_VERBOSE\)")
        listed=set(re.search(r"DIRECTORY_SERIAL_OBJS = \$\(addprefix build/mp/,(.*?)\)",mk)[1].split())
        for path in (ROOT/"src/net").glob("directory_*.c"):
            text=path.read_text(encoding="utf-8")
            if "SERIAL_VERBOSE" in text or re.search(r'#include "directory_(fetch|runtime)\.h"',text):
                self.assertIn(path.stem+".o",listed,path.name)

    def test_runtime_schema_distinguisher_and_cancel_lifetime(self):
        from tools.net.configure_directory import encode
        cc=shutil.which(os.environ.get("CC","cc"))
        if not cc:self.skipTest("host compiler required")
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp);(out/"test").mkdir()
            for name,flags in (("strict",[]),("sanitize",["-fsanitize=address,undefined","-fno-omit-frame-pointer"])):
                (out/"DIRNATIVE.CFG").write_bytes(encode("https://example.org","00"*32,b"\x30\x00"))
                (out/"DIRDCE.CFG").write_bytes(encode("https://example.org","00"*32,b"\x30\x00","dce",45150))
                exe=out/name
                built=subprocess.run([cc,"-std=c11","-Os","-g","-Wall","-Wextra","-Werror",*flags,"-DSERIAL_VERBOSE=1",
                    '-DDIRECTORY_CONFIG_ROOT="'+out.as_posix()+'"',"-I"+str(ROOT/"tests/fixtures/directory_kos"),"-I"+str(ROOT/"src"),
                    str(ROOT/"tests/directory_worker_test.c"),str(ROOT/"src/net/directory_runtime.c"),"-o",str(exe)],capture_output=True,text=True)
                self.assertEqual(built.returncode,0,built.stderr)
                result=subprocess.run([str(exe)],capture_output=True,text=True)
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)

    def test_concurrent_global_cap(self):
        cc=shutil.which(os.environ.get("CC","cc"))
        deps=Path(os.environ.get("DIRECTORY_DEPS",ROOT/"build/directory-deps"))
        if not cc or not (deps/"mbedtls/include/mbedtls/ssl.h").exists():self.skipTest("host compiler and pinned TLS headers required")
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp);probe=out/"cap.c"
            probe.write_text('#include "net/directory_fetch.h"\n#include <assert.h>\n#include <pthread.h>\n'
                'static void *run(void *p){(void)p;for(int i=0;i<100;i++){directory_fetch_diagnostic(DF_AUTH,2,0,0,200,0,0,0,1,0);directory_read_diagnostic(0,1000,"1000",2,0);}return 0;}\n'
                'int main(int argc,char **argv){(void)argv;if(argc>1){directory_read_diagnostic(1,1793800000,"1793800000",2,1);directory_read_diagnostic(0,1000,"1000x",0,0);directory_read_diagnostic(0,1000,"4294967296",0,0);directory_read_diagnostic(0,1000,"999999999999999",0,0);directory_read_diagnostic(0,1000,0,0,0);return 0;}pthread_t t[32];for(int i=0;i<32;i++)assert(!pthread_create(&t[i],0,run,0));for(int i=0;i<32;i++)assert(!pthread_join(t[i],0));return 0;}\n')
            result=subprocess.run([cc,"-std=c11","-Os","-Wall","-Wextra","-Werror","-ffunction-sections","-fdata-sections","-DSERIAL_VERBOSE=1",
                '-DMBEDTLS_CONFIG_FILE="directory_tls_profile.h"',"-I"+str(ROOT/"src"),"-I"+str(ROOT/"src/net"),"-I"+str(deps/"mbedtls/include"),
                str(probe),str(ROOT/"src/net/directory_fetch.c"),"-Wl,--gc-sections","-pthread","-o",str(out/"cap")],capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)
            run=subprocess.run([str(out/"cap")],capture_output=True,text=True)
            self.assertEqual(run.returncode,0,run.stderr)
            self.assertEqual(len(run.stdout.splitlines()),8)
            formatting=subprocess.run([str(out/"cap"),"format"],capture_output=True,text=True,check=True)
            self.assertEqual(formatting.stdout.splitlines(),[
                "DIR read=1 now=1793800000 sigtime=1793800000 body=2 rows=1",
                *["DIR read=0 now=1000 sigtime=0 body=0 rows=0"]*4])

    def test_failure_phases_cleanup_wire_and_cap(self):
        cc=shutil.which(os.environ.get("CC","cc"))
        deps=Path(os.environ.get("DIRECTORY_DEPS",ROOT/"build/directory-deps"))
        if not cc or not (deps/"mbedtls/include/mbedtls/ssl.h").exists():
            self.skipTest("host compiler and pinned directory TLS headers required")
        fixture=ROOT/"tests/directory_fetch_diagnostics_test.c"
        wraps=sorted(set(re.findall(r"__wrap_([a-zA-Z0-9_]+)\(",fixture.read_text())))
        network=[w for w in wraps if not w.startswith("mbedtls_")]
        renames=[flag for w in network for flag in ("-D"+w+"=fixture_"+w,"-D__wrap_"+w+"=fixture_"+w)]
        wraps=[w for w in wraps if w.startswith("mbedtls_")]
        flags=[cc,"-std=c11","-Os","-U_FORTIFY_SOURCE","-D_FORTIFY_SOURCE=0","-Wall","-Wextra","-Werror","-ffunction-sections","-fdata-sections",
               '-DMBEDTLS_CONFIG_FILE="directory_tls_profile.h"',"-I"+str(ROOT/"src"),"-I"+str(ROOT/"src/net"),"-I"+str(deps/"mbedtls/include")]
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp)
            sources=[fixture]+[ROOT/"src/net"/("directory_"+s+".c") for s in ("fetch","http","request")]
            cases=[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,30,31,32,33,34,35,36,40]
            reference={}
            for mode in (0,1,2):
                exe=out/("fixture"+str(mode))
                sanitize=["-g","-fsanitize=address,undefined","-fno-omit-frame-pointer"] if mode==2 else []
                result=subprocess.run([*flags,*renames,*sanitize,"-DDIRECTORY_DIAGNOSTIC_HOST_HEAP_BYTES=123456","-DSERIAL_VERBOSE="+str(int(mode!=0)),*map(str,sources),
                    "-Wl,--gc-sections",*["-Wl,--wrap="+w for w in wraps],"-o",str(exe)],capture_output=True,text=True)
                self.assertEqual(result.returncode,0,result.stderr)
                for case in cases:
                    ran=subprocess.run([str(exe),str(case)],capture_output=True,text=True)
                    self.assertEqual(ran.returncode,0,ran.stdout+ran.stderr)
                    stable=[line for line in ran.stdout.splitlines() if line.startswith("RESULT ")]
                    if mode==0:reference[case]=stable
                    else:self.assertEqual(stable,reference[case],str((mode,case)))
                    diag=[line for line in ran.stdout.splitlines() if line.startswith("DIR stage=")]
                    self.assertEqual(len(diag),0 if not mode else 8 if case==40 else 1)
                    for line in diag:
                        m=re.fullmatch(r"DIR stage=(cfg|dns|connect|hs|verify|http|auth) tls=(-?\d+) flags=([0-9a-f]+) http=(\d+) ms_dns=(\d+) ms_hs=(\d+) ms_total=(\d+) active=(\d+) heap=(\d+) phase=(\d+) error=(\d+) sys=(-?\d+)",line)
                        self.assertIsNotNone(m,line)
                        stage=m[1];rc=int(m[2]);verify=int(m[3],16)
                        http,dns_ms,hs_ms,elapsed,is_active,heap,phase,error,system_error=map(int,m.groups()[3:])
                        self.assertEqual(heap,123456)
                        self.assertEqual(is_active,0 if case in (30,31,32,33,34,35) else 1)
                        self.assertEqual(dns_ms,5 if phase>=9 else 0)
                        self.assertEqual(hs_ms,9996 if case==33 else 7 if phase>=15 else 0)
                        self.assertEqual(stage,"cfg" if phase<=8 else "dns" if phase==9 else "connect" if phase<=14 else "hs" if phase==15 else "verify" if phase==16 else "http" if phase<=21 else "auth")
                        if case==12:self.assertGreater(system_error,0)
                        expected=22 if case in (0,36,40) else 8 if case in (30,31) else 15 if case in (32,33) else 20 if case==34 else 18 if case==35 else case
                        self.assertEqual(phase,expected,str((mode,case,ran.stdout)))
                        if case in (3,4,5,6,7,8,15,18,19,20):self.assertEqual(rc,-7000-case)
                        if case==16:self.assertEqual(verify,0x1234)
                        if case==21:self.assertEqual(http,403)
                        if case in (0,22,36,40):self.assertEqual(http,200)
            for name in ("directory_fetch.c","directory_runtime.c"):
                before=out/name
                before.write_bytes(subprocess.check_output(["git","show","2d19c388:src/net/"+name],cwd=ROOT))
                objects=[]
                for index,source in enumerate((before,ROOT/"src/net"/name)):
                    obj=out/(name+str(index)+".o")
                    result=subprocess.run([*flags,"-I"+str(ROOT/"tests/fixtures/directory_kos"),"-DSERIAL_VERBOSE=0","-c",str(source),"-o",str(obj)],capture_output=True,text=True)
                    self.assertEqual(result.returncode,0,result.stderr)
                    subprocess.run(["strip","--strip-debug",str(obj)],check=True)
                    objects.append(obj.read_bytes())
                self.assertEqual(*objects,name)

if __name__=="__main__":unittest.main()
