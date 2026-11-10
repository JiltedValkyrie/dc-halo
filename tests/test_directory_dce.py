"""DCE exact Go-produced public vectors, real C Ed25519 and SHA256 providers."""
import base64
import ctypes as C
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from tests.test_directory_response import Crypto, Headers, Text, Trust, U8, P8
from tests import host_cc

ROOT=Path(__file__).resolve().parents[1]
class Entry(C.Structure):
    _fields_=[(x,C.c_char*n) for x,n in [('id',17),('key_id',17),('instance',17),('name',33)]]+[(x,C.c_uint32) for x in ('build','map_crc','ip','updated','expires','sequence','time')]+[('port',C.c_uint16)]+[(x,U8) for x in ('map','mode','score','players','capacity','flags')]
class Response(C.Structure):
    _fields_=[('entries',Entry*16),('master_time',C.c_uint32),('count',C.c_uint),('truncated',U8)]
class Ticket(C.Structure):
    _fields_=[('id',C.c_char*17),('ticket',U8*16),('master_time',C.c_uint32),('expires',C.c_uint32),('relay_ip',C.c_uint32),('relay_port',C.c_uint16),('relay_token',U8*16)]
class DceDirectory(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        deps=Path(os.environ.get('DIRECTORY_DEPS',ROOT/'build/directory-deps'))
        if not (deps/'native/monocypher.c').exists():raise unittest.SkipTest('requires prepared pinned directory dependencies')
        cls.temp=tempfile.TemporaryDirectory(prefix='dce-directory-');cls.addClassCleanup(cls.temp.cleanup)
        lib=Path(cls.temp.name)/'dce.so'
        sources=[ROOT/'src/net'/('directory_'+n+'.c') for n in ('dce','sign','response','listing','crypto')]
        sources += [deps/'native'/n for n in ('directory_native_crypto.c','monocypher.c','monocypher-ed25519.c')]
        sources += [deps/'mbedtls/library'/n for n in ('sha256.c','platform_util.c','platform.c')]
        subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Os','-shared','-fPIC','-DMBEDTLS_CONFIG_FILE="directory_tls_profile.h"',
            '-I'+str(ROOT/'src'),'-I'+str(ROOT/'src/net'),'-I'+str(deps/'native'),'-I'+str(deps/'mbedtls/include'),'-I'+str(deps/'mbedtls/library'),*map(str,sources),'-o',str(lib)],check=True)
        cls.lib=C.CDLL(str(lib));cls.addClassCleanup(host_cc.unload_library,cls.lib);cls.crypto=Crypto();cls.lib.directory_crypto_native(C.byref(cls.crypto))   # Windows: unload before the temp dir goes
        cls.v=json.loads((ROOT/'tests/fixtures/dce_directory_vectors.json').read_text())
        cls.pub=bytes.fromhex(cls.v['master_public'][8:])
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        cls.key=Ed25519PrivateKey.from_private_bytes(bytes.fromhex(cls.v['master_seed_hex']))
        cls.lib.directory_dce_read.argtypes=[C.POINTER(Response),P8,C.c_size_t,C.POINTER(Headers),C.POINTER(Trust),C.POINTER(Crypto),C.c_char_p]
        cls.lib.directory_dce_ticket_read.argtypes=[C.POINTER(Ticket),P8,C.c_size_t,C.POINTER(Headers),C.POINTER(Trust),C.POINTER(Crypto),C.c_char_p]
        cls.lib.directory_authorization.argtypes=[P8,P8,P8,C.c_char_p,C.c_char_p,C.c_uint32,P8,P8,C.c_size_t,C.c_void_p]
    @staticmethod
    def buf(b):return (U8*len(b)).from_buffer_copy(b)
    def read(self,obj=None,kind='list_response',stamp=None,now=None,raw=None,sign=True,nonce=None):
        fixture=self.v[kind];body=raw or (json.dumps(obj,separators=(',',':')).encode() if obj is not None else fixture['body'].encode())
        sig=(b'ed25519='+base64.b64encode(self.key.sign(body))) if sign else fixture['headers']['Signature'].encode()
        key=self.v['master_key_id'].encode();headers=Headers(Text(sig,len(sig)),Text(key,len(key)))
        trust=Trust(self.buf(self.pub),now or self.v["time"],4,1)
        trust.nonce=nonce
        out=Response() if kind=='list_response' else Ticket()
        fn=self.lib.directory_dce_read if kind=='list_response' else self.lib.directory_dce_ticket_read
        ok=fn(C.byref(out),self.buf(body),len(body),C.byref(headers),C.byref(trust),C.byref(self.crypto),(stamp or fixture['headers']['Signature-Time']).encode())
        return ok,out
    def test_go_exact_signed_list_and_ticket(self):
        ok,out=self.read(sign=False);self.assertEqual((ok,out.count),(1,1));e=out.entries[0]
        self.assertEqual((e.id.decode(),e.ip,e.port,e.build,e.map_crc),(self.v['server_id'],0x7f000001,5150,0x12345678,0x9abcdef0))
        ok,t=self.read(kind='challenge_response',sign=False);self.assertEqual(ok,1);self.assertEqual(bytes(t.ticket),bytes(range(16)))
    def test_signed_nonce(self):
        base=json.loads(self.v['list_response']['body']);n='ab'*16
        self.assertEqual(self.read(obj=dict(base,nonce=n),nonce=n.encode())[0],1)   # echoed
        self.assertEqual(self.read(obj=dict(base,nonce='cd'*16),nonce=n.encode())[0],0)   # another request's
        self.assertEqual(self.read(obj=base,nonce=n.encode())[0],0)   # asked, not echoed: a replayed reply
        self.assertEqual(self.read(obj=dict(base,nonce=n))[0],0)   # not asked
        self.assertEqual(self.read(obj=base)[0],1)   # old server, plain request
    def test_relay_grant_optional_and_strict(self):
        base=json.loads(self.v['challenge_response']['body']);token='ab'*16
        ok,t=self.read(obj=dict(base,relay={'host':'192.0.2.7','port':5400,'token':token}),kind='challenge_response')
        self.assertEqual((ok,t.relay_ip,t.relay_port,bytes(t.relay_token)),(1,0xc0000207,5400,bytes([0xab])*16))
        ok,t=self.read(kind='challenge_response',sign=False);self.assertEqual((ok,t.relay_ip),(1,0))
        for bad in [{'host':'example.org','port':5400,'token':token},{'host':'192.0.2.7','port':80,'token':token},
                    {'host':'192.0.2.7','port':5400,'token':'AB'*16},{'host':'192.0.2.7','port':5400},
                    {'host':'192.0.2.7','port':5400,'token':token,'x':1},{'host':'0.0.0.0','port':5400,'token':token}]:
            self.assertEqual(self.read(obj=dict(base,relay=bad),kind='challenge_response')[0],0,bad)
    def test_bad_signature_timestamp_namespace_and_expiry(self):
        original=json.loads(self.v['list_response']['body'])
        self.assertEqual(self.read(raw=self.v['list_response']['body'].replace('DCE fixture','BAD fixture').encode(),sign=False)[0],0)
        self.assertEqual(self.read(stamp=str(self.v['time']+1))[0],0)
        for field,value in [('family','native'),('protocol',2),('network_version',41),('ttl',91),('unknown',0)]:
            with self.subTest(field=field):
                obj=dict(original);obj[field]=value;self.assertEqual(self.read(obj)[0],0)
        self.assertEqual(self.read(now=self.v['time']+301)[0],0)
        # Rows and tickets age from the signed time, so a clock inside master's window keeps them (F-MP-CONSOLE-CLOCK).
        ok,out=self.read(now=self.v['time']+90);self.assertEqual((ok,out.count),(1,1))
        self.assertEqual(self.read(kind='challenge_response',now=self.v['time']+30)[0],1)
        self.assertEqual(self.read(kind='challenge_response',now=self.v['time']+301)[0],0)
    def test_entry_bounds_and_duplicate_rows(self):
        original=json.loads(self.v['list_response']['body'])
        for field,value in [('capacity',1),('capacity',9),('flags',4),('players',0),('map',256),('score',11),('network_version',41),('name','bad\nname'),('expires',self.v['time']+91),('reachable',False),('endpoint',{'ip':'999.1.1.1','port':5150}),('endpoint',{'ip':'127.0.0.1','port':5151})]:
            with self.subTest(field=field,value=value):
                obj=json.loads(json.dumps(original));obj['servers'][0][field]=value
                ok,out=self.read(obj);self.assertEqual((ok,out.count),(1,0))
        for count in (2,17):
            obj=dict(original);obj['servers']=original['servers']*count;self.assertEqual(self.read(obj)[0],0)
        raw=self.v['list_response']['body'].replace('"ttl":90','"ttl":90,"ttl":90').encode()
        self.assertEqual(self.read(raw=raw)[0],0)
    def test_go_exact_http_and_udp_signatures(self):
        seed=self.buf(bytes.fromhex(self.v['host_seed_hex']));secret=(U8*64)();public=(U8*32)()
        self.lib.crypto_ed25519_key_pair(secret,public,seed)
        body=self.v['put_body'].encode();auth=C.create_string_buffer(257)
        self.assertEqual(self.lib.directory_authorization(secret,public,self.buf(self.pub),b'PUT',self.v['put_path'].encode(),self.v['time'],self.buf(b'\xcc'*16),self.buf(body),len(body),auth),1)
        self.assertEqual(auth.value.decode(),self.v['authorization'])
        challenge=bytes.fromhex(self.v['udp_challenge_hex']);ack=(U8*121)()
        self.assertEqual(self.lib.directory_proof_reply(self.buf(challenge),self.buf(bytes(range(16))),self.buf(self.pub),secret,ack),1)
        self.assertEqual(bytes(ack).hex(),self.v['udp_ack_hex'])
        for offset in (0,8,9,25,57,120):
            bad=bytearray(challenge);bad[offset]^=1
            self.assertEqual(self.lib.directory_proof_reply(self.buf(bad),self.buf(bytes(range(16))),self.buf(self.pub),secret,ack),0)
            self.assertEqual(bytes(ack),bytes(121))
if __name__=='__main__':unittest.main()
