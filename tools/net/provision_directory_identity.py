"""Create PRIVATE persistent HALONETK host-signing VMS. Never share/upload.

Separate from ratcheted HALONETR entropy state, so approved public identity
survives RNG rotation. Install on exactly one VMU; output uses exclusive create.
Only the PUBLIC key printed by this tool goes to the directory operator.
"""
import argparse
import binascii
import hashlib
import os
from pathlib import Path
import secrets
import struct

def package(seed):
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
    from cryptography.hazmat.primitives.serialization import Encoding,PublicFormat
    if len(seed)!=32:raise ValueError('32-byte OS random seed required')
    public=Ed25519PrivateKey.from_private_bytes(seed).public_key().public_bytes(Encoding.Raw,PublicFormat.Raw)
    body=b'DCESIGN1'+seed+public
    body+=hashlib.sha256(body).digest()
    header=bytearray(128);header[:16]=b'Halo host key'.ljust(16,b' ')
    header[16:48]=b'Private directory host identity'.ljust(32,b' ')
    header[48:55]=b'HaloDCE';struct.pack_into('<I',header,72,len(body))
    data=header+body;struct.pack_into('<H',data,70,binascii.crc_hqx(data,0))
    return bytes(data),public

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--output',type=Path,required=True)
    a=p.parse_args();data,public=package(secrets.token_bytes(32))
    fd=os.open(a.output,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    with os.fdopen(fd,'wb') as f:f.write(data);f.flush();os.fsync(f.fileno())
    print('PUBLIC approval key: ed25519:'+public.hex())
    print('Private HALONETK created. Keep private; install on ONE VMU only.')
if __name__=='__main__':main()
