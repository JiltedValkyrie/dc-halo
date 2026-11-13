"""Extract pinned native MbedTLS for the directory client. No network fetch."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import subprocess
import tarfile

REVISION='899219cc0a14b03bc12f0517a1e9ee4c37158af8'
PREFIX='port/third_party/mbedtls/'

def require_pin(source,revision):
    """Plain message when the checkout lacks the pinned commit; git's own error names neither the pin nor the fix."""
    held=subprocess.run(['git','-c',f'safe.directory={Path(source).as_posix()}','-C',str(source),'cat-file','-e',revision+'^0'],capture_output=True)   # ^0 peels to the commit like ^{commit}; MSYS2's git (make's PATH) is a Cygwin program and its runtime brace-expands ^{commit} to ^commit: 'lacks pinned commit' with the pin held (#313)
    if held.returncode:
        raise SystemExit(f'OpenCE checkout lacks pinned commit {revision}. Run: git -C <OPENCE_SOURCE> fetch origin {revision} (no checkout needed). See docs/MULTIPLAYER_BUILD.md.')

def prepare(source,output):
    source,output=Path(source).resolve(),Path(output).resolve()
    if output==source or source in output.parents:
        raise ValueError('output must be outside upstream checkout')
    if output.exists() and (not output.is_dir() or any(output.iterdir())):
        raise FileExistsError('existing artifacts preserved; choose fresh output')
    require_pin(source,REVISION)
    # OPENCE_SOURCE may be the checkout or its source/ folder; archive takes its path from the root
    root=subprocess.run(['git','-c',f'safe.directory={source.as_posix()}','-C',str(source),'rev-parse','--show-toplevel'],
        check=True,capture_output=True,text=True).stdout.strip()
    data=subprocess.run(['git','-c',f'safe.directory={root}',
        '-C',root,'archive',REVISION,PREFIX],check=True,capture_output=True).stdout
    output.mkdir(parents=True,exist_ok=True)
    hashes={}
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        for member in archive:
            if not member.isfile(): continue
            relative=member.name.removeprefix(PREFIX)
            path=Path(relative)
            if member.name==relative or path.is_absolute() or '..' in path.parts:
                raise ValueError('invalid immutable archive path')
            if path.parts[0] not in ('include','library','LICENSE','LICENSES'):continue
            payload=archive.extractfile(member).read()
            target=output/path;target.parent.mkdir(parents=True,exist_ok=True)
            with target.open('xb') as stream:stream.write(payload)
            hashes[relative]=hashlib.sha256(payload).hexdigest()
    with (output/'provenance.json').open('x') as stream:
        json.dump({'revision':REVISION,'files':hashes},stream,indent=2)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args();prepare(a.source,a.output)
