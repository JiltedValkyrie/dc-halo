"""Write public native directory configuration; contains no private credentials."""
import argparse
from pathlib import Path
import re
import struct
from urllib.parse import urlsplit

def network_version(family='native'):
    root=Path(__file__).resolve().parents[2]
    header=root/('src/net_proto.h' if family=='dce' else 'src/net/copyleft/opence_session.h')
    name='NET_DIRECTORY_VERSION' if family=='dce' else 'OPENCE_SESSION_NETWORK_VERSION'
    match=re.search(r'^#define '+name+r' ([0-9]+)u?\b',header.read_text(),re.M)
    if not match:raise ValueError('native client network version missing')
    return int(match.group(1))

def encode(url, key, certificate, family='native', advertised_port=0):
    if family not in ('native','dce'):raise ValueError('unknown directory family')
    if advertised_port and (family!='dce' or not 1024<=advertised_port<=65535):raise ValueError('DCE advertised port must be 1024..65535 or zero')
    parsed=urlsplit(url)
    if parsed.scheme!='https' or parsed.username or parsed.password or parsed.port not in (None,443) or parsed.path not in ('','/') or parsed.query or parsed.fragment:
        raise ValueError('HTTPS origin on port443 required')
    host=parsed.hostname or ''
    if not re.fullmatch(r'[A-Za-z0-9.-]{1,253}',host):raise ValueError('invalid hostname')
    key=key.removeprefix('ed25519:')
    if not re.fullmatch(r'[0-9a-fA-F]{64}',key):raise ValueError('pinned Ed25519 public key required')
    if not 1<=len(certificate)<=2048:raise ValueError('DER trust anchor required, max2048 bytes')
    prefix=(b'DCEDIR02' if family=='dce' else b'DCEDIR01')+struct.pack('<HHH',network_version(family),len(host),len(certificate))+bytes.fromhex(key)
    if family=='dce':prefix+=struct.pack('<H',advertised_port)
    return prefix+host.encode('ascii')+certificate

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--url',required=True);p.add_argument('--public-key',required=True)
    p.add_argument('--ca-der',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
    p.add_argument('--family',choices=('dce','native'),default='dce')
    p.add_argument('--advertised-port',type=int,default=0,help='Operator-approved external game port; zero uses local game port')
    p.add_argument('--replace',action='store_true',help='Overwrite an existing config, as after a version bump')
    a=p.parse_args();data=encode(a.url,a.public_key,a.ca_der.read_bytes(),a.family,a.advertised_port)
    with a.output.open('wb' if a.replace else 'xb') as f:f.write(data)
    print('Public directory config created. Private VMU provisioning remains separate.')
if __name__=='__main__':main()
