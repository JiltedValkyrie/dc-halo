"""Create PRIVATE per-device HALONETR VMS using OS CSPRNG. Never upload/share.

Install once on one VMU with your existing VMU manager. Never reinstall the
initial file or restore an old/clone VMU after use: that repeats RNG state.
The runtime writes/readbacks a new state before releasing entropy. VMU storage
cannot prevent malicious rollback; this is an explicit device limitation.
"""
import argparse
import binascii
import hashlib
import os
from pathlib import Path
import secrets
import struct
import time

def package(seed, now, trust_clock=False, days=30):
    if len(seed) != 32 or not 1 <= days <= 90:
        raise ValueError('32-byte OS seed and trust lifetime 1..90 days required')
    body = bytearray(96)
    body[:8] = b'DCERN001'
    body[8:40] = seed
    struct.pack_into('<IIIII', body, 40, 0, int(trust_clock), now, now, now + days*86400)
    body[64:] = hashlib.sha256(body[:64]).digest()
    # KOS vmu_hdr_t:128 bytes, no icon/eyecatcher, CRC16-CCITT initial0.
    header = bytearray(128)
    header[:16] = b'Halo network RNG'
    header[16:48] = b'Private device network seed'.ljust(32,b' ')
    header[48:55] = b'HaloDCE'
    struct.pack_into('<I',header,72,len(body))
    data = header + body
    struct.pack_into('<H',data,70,binascii.crc_hqx(data,0))
    return bytes(data)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--trust-console-clock',action='store_true',
        help='Explicitly attest console UTC clock is correct before first use; without this TLS refuses')
    p.add_argument('--trust-days',type=int,default=30)
    a = p.parse_args()
    data = package(secrets.token_bytes(32),int(time.time()),a.trust_console_clock,a.trust_days)
    # Never overwrite a seed or an unrelated artifact. No seed bytes in logs.
    fd = os.open(a.output,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    with os.fdopen(fd,'wb') as f:
        f.write(data);f.flush();os.fsync(f.fileno())
    print('Private HALONETR VMS created. Install once on ONE VMU; never share or restore after use.')
if __name__ == '__main__': main()
