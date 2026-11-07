"""Check the recovered native integration, not live interoperability.

OFF-source equality compares against the exact pre-recovery commit. Host
fixtures may skip private source/assets; those skips stay visible in the report.
No game, public host, emulator or deployment is started.
"""
from __future__ import annotations
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
GUARDED = ('src/level.c','src/gameplay.c','src/gameplay.h','src/weapon.c',
           'src/weapon.h','src/net/copyleft/opence_lobby.c','src/net/copyleft/opence_lobby.h',
           'src/menu.c','src/menu.h','src/net/menu_net.c')
MODULES = ('test_chupathingy_probe','test_chupathingy_flow','test_chupathingy_admission',
           'test_opence_authority','test_opence_prediction','test_opence_reports',
           'test_opence_distributed','test_opence_session','test_opence_transport',
           'test_opence_content','test_opence_control','test_opence_world',
           'test_opence_tick','test_opence_weapons','test_opence_level_tick',
           'test_opence_level_authority','test_gameplay_native_tick')

def off_source(text: str) -> str:
    result = []
    state = None
    for line in text.splitlines(keepends=True):
        if line.endswith('/* POC-ONLY BEGIN */\n'):
            if state is not None: raise ValueError('nested generated guard')
            state = True
        elif line == '#else /* POC-ONLY BASELINE */\n':
            if state is not True: raise ValueError('unbalanced generated guard')
            state = False
        elif line == '#endif /* POC-ONLY END */\n':
            if state is not False: raise ValueError('unbalanced generated guard')
            state = None
        elif state is None or state is False:
            result.append(line)
    if state is not None: raise ValueError('unterminated generated guard')
    return ''.join(result)

def main() -> int:
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    if not shutil.which(os.environ.get('CC','gcc')):
        parser.error('host compiler absent; a skipped compile is not qualification')
    receipt=json.loads((ROOT/'tools/net/chupathingy_runtime_receipt.json').read_text())
    checked=[]
    for name in GUARDED:
        baseline=subprocess.check_output(['git','show',receipt['input_head']+':'+name],cwd=ROOT).decode()
        if off_source((ROOT/name).read_text()) != baseline:
            raise RuntimeError('CROSSPLAY build-OFF source changed: '+name)
        checked.append(name)
    args.report.parent.mkdir(parents=True,exist_ok=True)
    logs=args.report.parent/'chupa-runtime-logs'
    logs.mkdir(exist_ok=True)
    def run(module: str) -> dict:
        if not (ROOT/'tests'/(module+'.py')).is_file():
            return {'module':module,'exit_code':1,'error':'required test module missing'}
        try:
            p=subprocess.run([sys.executable,'-m','unittest','-v','tests.'+module],cwd=ROOT,
                capture_output=True,text=True,timeout=300,env=dict(os.environ,PYTHONPATH=str(ROOT)))
            text=p.stdout+p.stderr; code=p.returncode
        except subprocess.TimeoutExpired:
            text='TIMEOUT: not qualified\n'; code=124
        (logs/(module+'.log')).write_text(text)
        count=re.search(r'Ran (\d+) tests?',text)
        skips=len(re.findall(r'\.\.\. skipped ',text))
        item={'module':module,'exit_code':code,'tests':int(count[1]) if count else 0,'skipped':skips}
        print(json.dumps(item),flush=True)
        return item
    with ThreadPoolExecutor(max_workers=4) as pool:
        results=list(pool.map(run,MODULES))
    report={'off_source_identical':checked,'modules':results,
            'gameplay_accepted':False,'target_qualified':False,
            'scope':'source isolation and host/synthetic tests; not a target build'}
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    return int(any(r['exit_code'] for r in results))
if __name__=='__main__': raise SystemExit(main())
