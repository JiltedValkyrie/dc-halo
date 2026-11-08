#!/usr/bin/env python3
"""Flycast tester launcher: no router setup, no address typed or shown.

Prepares one kit folder, then starts Flycast. Run with Flycast closed.
  python tester.py --config kit.json

Each launch writes a fresh random seed. It reads directory time from a reply signed by the
pinned master key and refuses to arm the console clock if this PC disagrees by over 300 s.
A seed is never restored, reused or shared. The identity stays in the kit's own VMU; only its
public key leaves this machine.

Two choices stay with the project owner; kit.json must state both:
  enrollment: {"mode":"manual"}                       print public key for an operator to approve
              {"mode":"endpoint","url":...,"token_env":...}  enroll through the given endpoint
  image:      {"source":"local","path":...,"sha256":...}
              {"source":"url","url":...,"sha256":...}
"""
import argparse
import base64
import binascii
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import struct
import subprocess
import sys
import time
import urllib.request

VMU_BYTES, BLOCK, FREE, END = 128*1024, 512, 0xfffc, 0xfffa
ROOT_HEX = '5555555555555555555555555555555501ffffff6400000000000000000000000000000000000000000000000000000019981127000059040000000000000000ff000000ff00fe000100fd000d000500c8001f00'
MAX_SKEW = 300
TRUST_DAYS = 1


class KitError(Exception):
    pass


def blank_vmu():
    data = bytearray(VMU_BYTES)
    root = bytes.fromhex(ROOT_HEX)
    data[255*BLOCK:255*BLOCK+len(root)] = root
    for i in range(256):
        value = FREE
        if i >= 241:
            value = END if i == 241 or i >= 254 else i-1
        struct.pack_into('<H', data, 254*BLOCK+i*2, value)
    return data


def _find(data, name):
    empty = None
    for block in range(253, 240, -1):
        for n in range(16):
            at = block*BLOCK+n*32
            if not data[at]:
                empty = at if empty is None else empty
            elif data[at+4:at+16].rstrip(b'\0') == name.encode():
                return at, empty
    return None, empty


def put_file(data, name, payload):
    """One-block files only, matching the browser's VMU writer."""
    if not re.fullmatch('[A-Z0-9]{1,12}', name) or len(payload) > BLOCK:
        raise KitError('bad VMU file')
    at, empty = _find(data, name)
    if at is not None:
        block = struct.unpack_from('<H', data, at+2)[0]
    else:
        fat = 254*BLOCK
        block = next((b for b in range(199, -1, -1) if struct.unpack_from('<H', data, fat+b*2)[0] == FREE), None)
        if empty is None or block is None:
            raise KitError('VMU is full')
        data[empty:empty+32] = bytes(32)
        data[empty] = 0x33
        struct.pack_into('<H', data, empty+2, block)
        data[empty+4:empty+4+len(name)] = name.encode()
        data[empty+16:empty+24] = bytes([0x20, 0, 1, 1, 0, 0, 0, 6])
        struct.pack_into('<H', data, empty+24, 1)
        struct.pack_into('<H', data, fat+block*2, END)
    data[block*BLOCK:(block+1)*BLOCK] = payload.ljust(BLOCK, b'\0')


def get_file(data, name):
    at, _ = _find(data, name)
    if at is None:
        return None
    block = struct.unpack_from('<H', data, at+2)[0]
    return bytes(data[block*BLOCK:(block+1)*BLOCK])


def _vms(body, short, long):
    out = bytearray(128)
    out[:16] = short.ljust(16).encode()
    out[16:48] = long.ljust(32).encode()
    out[48:55] = b'HaloDCE'
    struct.pack_into('<I', out, 72, len(body))
    out += body
    struct.pack_into('<H', out, 70, binascii.crc_hqx(bytes(out), 0))
    return bytes(out)


def _ed25519():
    from cryptography.hazmat.primitives.asymmetric import ed25519
    return ed25519


def _public(seed):
    from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
    return _ed25519().Ed25519PrivateKey.from_private_bytes(seed).public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)


def identity_vms(seed):
    body = b'DCESIGN1'+seed+_public(seed)
    return _vms(body+hashlib.sha256(body).digest(), 'Halo host key', 'Private directory host identity')


def seed_vms(seed, utc, days=TRUST_DAYS):
    body = bytearray(96)
    body[:8] = b'DCERN001'
    body[8:40] = seed
    struct.pack_into('<IIIII', body, 40, 0, 1, utc, utc, utc+days*86400)
    body[64:] = hashlib.sha256(body[:64]).digest()
    return _vms(bytes(body), 'Halo network RNG', 'Private device network seed')


def identity_of(data):
    raw = get_file(data, 'HALONETK')
    if raw is None:
        return None
    body = raw[128:232]
    if body[:8] != b'DCESIGN1' or hashlib.sha256(body[:72]).digest() != body[72:]:
        raise KitError('The kit VMU identity is damaged')
    return body[8:40]


def signed_time(url, master_hex, opener=urllib.request.urlopen):
    """UTC from the directory's signed list: body bytes, signature and master.time all checked."""
    with opener(url.rstrip('/')+'/v1/dce/servers?limit=1', timeout=15) as reply:
        body = reply.read(65536)
        signature, stamp = reply.headers.get('Signature', ''), reply.headers.get('Signature-Time', '')
    if not signature.startswith('ed25519='):
        raise KitError('Directory reply is not signed')
    try:
        _ed25519().Ed25519PublicKey.from_public_bytes(bytes.fromhex(master_hex)).verify(base64.b64decode(signature[8:], validate=True), body)
        utc = json.loads(body)['master']['time']
    except Exception as exc:
        raise KitError('Directory reply failed verification') from exc
    if not isinstance(utc, int) or str(utc) != stamp:
        raise KitError('Directory time failed verification')
    return utc


def check_clock(server_utc, local_utc):
    if abs(server_utc-local_utc) > MAX_SKEW:
        raise KitError('This PC clock is off by more than 5 minutes. Set the time, then try again.')


def enroll(config, public_key, opener=urllib.request.urlopen):
    mode = config.get('mode')
    text = 'ed25519:'+public_key.hex()
    if mode == 'manual':
        print('Send this public key to the project to be approved:\n  '+text)
        return
    if mode != 'endpoint':
        raise KitError('kit.json must choose an enrollment mode')
    token = os.environ.get(config.get('token_env', ''), '')

    def post(route, body=None):
        request = urllib.request.Request(config['url'].rstrip('/')+'/'+route, method='POST',
                                         data=b'' if body is None else json.dumps(body).encode(),
                                         headers={'Content-Type': 'application/json', **({'Authorization': 'Bearer '+token} if token else {})})
        with opener(request, timeout=15) as reply:
            return json.loads(reply.read(4096))
    conf = post('config')
    challenge = post('challenge', {'publicKey': text})
    if challenge.get('publicKey') != text or challenge.get('masterKeyId') != conf.get('masterKeyId'):
        raise KitError('Enrollment reply did not match')
    return conf, challenge


def proof_text(conf, challenge, text):
    return '\n'.join(['DCE-Device-Enrollment-v1', conf['masterKeyId'], text, challenge['challenge'], str(challenge['expires']), challenge['sessionBinding']]).encode()


def register(config, conf, challenge, seed, opener=urllib.request.urlopen):
    text = 'ed25519:'+_public(seed).hex()
    signature = _ed25519().Ed25519PrivateKey.from_private_bytes(seed).sign(proof_text(conf, challenge, text))
    token = os.environ.get(config.get('token_env', ''), '')
    request = urllib.request.Request(config['url'].rstrip('/')+'/register', method='POST',
                                     data=json.dumps({'publicKey': text, 'challenge': challenge['challenge'], 'signature': base64.b64encode(signature).decode()}).encode(),
                                     headers={'Content-Type': 'application/json', **({'Authorization': 'Bearer '+token} if token else {})})
    with opener(request, timeout=15) as reply:
        result = json.loads(reply.read(2048))
    if result.get('ok') is not True or result.get('approved') is not True or result.get('publicKey') != text:
        raise KitError('Enrollment was refused')


def fetch_image(config, kit):
    source, want = config.get('source'), config.get('sha256', '')
    if source == 'local':
        path = Path(config['path'])
    elif source == 'url':
        path = kit/'halo-dce.cdi'
        if not path.exists():
            with urllib.request.urlopen(config['url'], timeout=60) as reply, open(str(path)+'.part', 'wb') as out:
                shutil.copyfileobj(reply, out)
            os.replace(str(path)+'.part', path)
    else:
        raise KitError('kit.json must choose an image source')
    digest = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            digest.update(chunk)
    if not re.fullmatch('[0-9a-f]{64}', want) or digest.hexdigest() != want:
        raise KitError('The game image does not match the expected hash')
    return path


def write_atomic(path, data):
    temp = str(path)+'.new'
    fd = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, 'wb') as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(temp, path)


def prepare_vmu(path, utc):
    """Kit-owned VMU only. Keeps saves and identity, replaces only the seed."""
    data = bytearray(path.read_bytes()) if path.exists() else blank_vmu()
    if len(data) != VMU_BYTES:
        raise KitError('The kit VMU is damaged')
    seed = identity_of(data)
    created = seed is None
    if created:
        seed = secrets.token_bytes(32)
        put_file(data, 'HALONETK', identity_vms(seed))
    put_file(data, 'HALONETR', seed_vms(secrets.token_bytes(32), utc))
    write_atomic(path, bytes(data))
    return seed, created


def enroll_once(config, seed, marker, opener=urllib.request.urlopen):
    """Enroll until it has worked once for this key. The marker, not the identity, says so: a failed try runs again next launch."""
    public = _public(seed).hex()
    try:
        if marker.read_text().strip() == public:
            return
    except OSError:
        pass
    try:
        reply = enroll(config, _public(seed), opener)
        if not reply:
            return   # manual: printed again every run, since only the operator can approve it
        register(config, *reply, seed, opener)
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as exc:   # URLError and HTTPError are OSError; bad JSON is ValueError
        raise KitError('Online setup failed. Check your connection and run this again. Your saves are safe.') from exc
    write_atomic(marker, public.encode())


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--config', type=Path, required=True)
    parser.add_argument('--prepare-only', action='store_true')
    args = parser.parse_args()
    config = json.loads(args.config.read_text())
    kit = args.config.resolve().parent
    data = kit/'data'
    data.mkdir(exist_ok=True)
    image = fetch_image(config.get('image', {}), kit)
    utc = signed_time(config['directory'], config['master_public'])
    check_clock(utc, int(time.time()))
    seed, _ = prepare_vmu(data/'vmu_save_A1.bin', utc)
    enroll_once(config.get('enrollment', {}), seed, data/'enrolled')
    (kit/'emu.cfg').write_text('[config]\nDreamcast.ContentPath =\n[network]\nEmulateBBA = yes\nEnable = no\n')
    if args.prepare_only:
        print('Ready.')
        return 0
    env = dict(os.environ, FLYCAST_HOME=str(kit), FLYCAST_CONFIG_DIR=str(kit), FLYCAST_DATA_DIR=str(data))
    return subprocess.call([config.get('flycast', 'flycast'), str(image)], cwd=kit, env=env)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except KitError as exc:
        print(exc, file=sys.stderr)
        sys.exit(1)
