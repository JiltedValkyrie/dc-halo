"""Prepare immutable native crypto sources without enabling any game target.

Read exact OpenCE git objects, not possibly edited checkout files. Monocypher
files remain unchanged. Extract only SHA256, constant-time equality and native
Ed25519 verification/small-order conversion functions from p2p_crypto.c.
Output includes original source, licenses and hashes; never local path metadata.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

OPENCE_REVISION = '899219cc0a14b03bc12f0517a1e9ee4c37158af8'
CRYPTO_SOURCE = 'port/linux/src/p2p_crypto.c'
MONOCYPHER_ROOT = 'port/third_party/monocypher/'
MONOCYPHER_FILES = ('monocypher.c', 'monocypher.h', 'monocypher-ed25519.c',
                    'monocypher-ed25519.h', 'LICENCE.md', 'README.md')

def native_function(source, name):
    matches = re.findall(r'(?ms)^int ' + re.escape(name) + r'\([^)]*\)\s*\{.*?^\}', source)
    if len(matches) != 1:
        raise ValueError(f'expected one pinned native function: {name}')
    return matches[0]

def require_pin(source, revision):
    """Plain message when the checkout lacks the pinned commit; git's own error names neither the pin nor the fix."""
    held = subprocess.run(['git', '-c', f'safe.directory={Path(source).as_posix()}', '-C', str(source), 'cat-file', '-e',
                           revision + '^0'], capture_output=True)   # ^0 peels to the commit like ^{commit}; MSYS2's git (make's PATH) is a Cygwin program and its runtime brace-expands ^{commit} to ^commit: 'lacks pinned commit' with the pin held (#313)
    if held.returncode:
        raise SystemExit(f'OpenCE checkout lacks pinned commit {revision}. Run: git -C <OPENCE_SOURCE> fetch origin {revision} '
                         '(no checkout needed). See docs/MULTIPLAYER_BUILD.md.')

def prepare(source: Path, output: Path):
    source, output = source.resolve(), output.resolve()
    if output == source or source in output.parents:
        raise ValueError('output must be outside upstream checkout')
    if output.exists() and (not output.is_dir() or any(output.iterdir())):
        raise FileExistsError('use a fresh or empty output directory; existing artifacts are preserved')
    require_pin(source, OPENCE_REVISION)
    output.mkdir(parents=True, exist_ok=True)
    snapshots = output / 'pinned_source'
    snapshots.mkdir(exist_ok=True)
    paths = [CRYPTO_SOURCE, 'LICENSE'] + [MONOCYPHER_ROOT + name for name in MONOCYPHER_FILES]
    blobs, hashes = {}, {}
    for path in paths:
        data = subprocess.run(['git', '-c', f'safe.directory={source.as_posix()}',
                               '-C', str(source), 'show', f'{OPENCE_REVISION}:{path}'],
                              capture_output=True, check=True, timeout=30).stdout
        blobs[path] = data
        hashes[path] = hashlib.sha256(data).hexdigest()
        target = snapshots / path
        target.parent.mkdir(parents=True, exist_ok=True)
        with target.open('xb') as stream:
            stream.write(data)
        if path.startswith(MONOCYPHER_ROOT):
            with (output / Path(path).name).open('xb') as stream:
                stream.write(data)
    upstream = blobs[CRYPTO_SOURCE].decode('utf-8')
    start = upstream.index('struct sha256\n')
    end = upstream.index('void p2p_hmac_sha256(')
    sha = upstream[start:end].rstrip()
    names = ('p2p_equal', 'p2p_ed25519_to_x25519', 'p2p_ed25519_verify')
    pieces = [native_function(upstream, name) for name in names]
    native = ('/* Generated from pinned OpenCE ' + OPENCE_REVISION + '.\n'
              ' * Original p2p_crypto.c and OpenCE LICENSE preserved under pinned_source/.\n'
              ' * Functions unchanged; unrelated platform/game functions excluded. */\n'
              '#include <stddef.h>\n#include <string.h>\n'
              '#include "monocypher.h"\n#include "monocypher-ed25519.h"\n'
              '#define P2P_KEY_SIZE 32\n'
              '_Static_assert(sizeof(unsigned int) == 4, "native SHA256 requires32bit uint");\n\n'
              + sha + '\n\n' + '\n\n'.join(pieces) + '\n')
    with (output / 'directory_native_crypto.c').open('x', encoding='utf-8', newline='\n') as stream:
        stream.write(native)
    header = (
        '#ifndef DCE_PINNED_NATIVE_CRYPTO_H\n#define DCE_PINNED_NATIVE_CRYPTO_H\n'
        'void p2p_sha256(const void *, int, unsigned char *);\n'
        'int p2p_ed25519_verify(const unsigned char *, const void *, int, const unsigned char *);\n'
        '#endif\n')
    with (output / 'directory_native_crypto.h').open('x', encoding='utf-8', newline='\n') as stream:
        stream.write(header)
    manifest = {'opence_revision': OPENCE_REVISION, 'monocypher_version': '4.0.3',
                'source_sha256': hashes, 'extracted_functions': ['p2p_sha256 + static helpers', *names],
                'generated_sha256': hashlib.sha256(native.encode()).hexdigest(),
                'licenses': ['pinned_source/LICENSE', 'LICENCE.md']}
    with (output / 'provenance.json').open('x', encoding='utf-8', newline='\n') as stream:
        stream.write(json.dumps(manifest, indent=2) + '\n')
    return output

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path, help='OPENCE_SOURCE checkout root')
    parser.add_argument('--output', required=True, type=Path, help='owned build output outside upstream')
    args = parser.parse_args()
    prepare(args.source, args.output)
    print('Pinned directory crypto sources prepared; no game target changed.')

if __name__ == '__main__': main()
