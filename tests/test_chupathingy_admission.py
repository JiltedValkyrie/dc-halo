"""Real loopback UDP/TCP; SYNTHETIC host. Never a Chupathingy gameplay test."""
from __future__ import annotations
import ctypes
import json
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch
from tools.net import chupathingy_admission as cp
from tools.net.build_chupathingy_poc import build

ROOT = Path(__file__).resolve().parents[1]
TOKEN = bytes(range(16))


def frame(kind: int, payload: bytes) -> bytes:
    size = len(payload) + 4
    return struct.pack('!H', size << 4 | 12) + b'\x01' + payload + bytes([kind])


def record(local: bool, version: int = 42) -> bytes:
    b = bytearray(13120 if version == 32 else 13136)
    name = b'levels\\test\\bloodgulch\\bloodgulch\x00'
    b[36:36+len(name)] = name
    struct.pack_into('<I',b,188,2)
    b[269] = 1; b[270] = 2
    struct.pack_into('<H',b,274,2)
    for i in range(128):
        b[276+i*68+64] = 255
        b[8982+i*32+28] = 255
    b[276+64] = 0; b[276+68+64] = 1
    struct.pack_into('<H',b,8980,2 if local else 1)
    b[8982] = ord('P'); b[8982+28] = 0
    if local:
        b[9014] = ord('D'); b[9014+28] = 1; b[9014+31] = 1
    return bytes(b)


def fragments(local: bool, version: int = 42) -> bytes:
    b=record(local, version)
    return b''.join(frame(6,struct.pack('!HHH',len(b),off,len(b[off:off+3584]))+
                        b[off:off+3584].ljust(3584,b'\0')) for off in range(0,len(b),3584))


class Peer:
    def __init__(self, *, version=42, maximum=2, refuse=None, malformed=False, wrong_nonce=False):
        self.version=version;self.maximum=maximum;self.refuse=refuse
        self.malformed=malformed;self.wrong_nonce=wrong_nonce;self.requests=[];self.errors=[]
        self.tcp=socket.socket(socket.AF_INET,socket.SOCK_STREAM)
        self.tcp.bind(('127.0.0.1',0));self.port=self.tcp.getsockname()[1]
        self.tcp.listen(1);self.tcp.settimeout(2)
        self.udp=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
        self.udp.bind(('127.0.0.1',self.port));self.udp.settimeout(2)
        self.thread=threading.Thread(target=self._run,daemon=True)

    def __enter__(self):self.thread.start();return self
    def __exit__(self,*exc):
        self.thread.join(3)
        self.udp.close();self.tcp.close()
        if self.thread.is_alive():raise AssertionError('fixture thread did not finish')
        if self.errors:raise self.errors[0]

    def _advert(self,nonce):
        b=bytearray(276);b[:8]=nonce
        struct.pack_into('<HHH',b,52,self.port,2,0)
        struct.pack_into('<HBB',b,90,self.version,1,0)
        name=b'levels\\test\\bloodgulch\\bloodgulch\0';b[120:120+len(name)]=name
        struct.pack_into('<hhhhhH',b,248,2,1,1,self.maximum,15,2)
        b[260:276]=TOKEN
        return frame(2,b)

    @staticmethod
    def _receive(s):
        def take(n):
            out=b''
            while len(out)<n:
                part=s.recv(n-len(out))
                if not part:raise EOFError()
                out+=part
            return out
        head=take(2);size=struct.unpack('!H',head)[0]>>4
        if not 4<=size<=4095:raise AssertionError('bad outgoing C frame')
        return head+take(size-2)

    def _run(self):
        try:
            query,addr=self.udp.recvfrom(64)
            assert len(query)==16
            nonce=query[7:15]
            if self.wrong_nonce:
                self.udp.sendto(self._advert(b'wrong123'),addr)
            self.udp.sendto(self._advert(nonce),addr)
            if self.version not in (32,42) or self.maximum!=2:return
            conn,_=self.tcp.accept()
            with conn:
                conn.settimeout(2)
                while True:
                    try:p=self._receive(conn)
                    except EOFError:return
                    kind=p[-1];self.requests.append(kind)
                    if kind==12:
                        assert len(p)==(116 if self.version==32 else 350) and p[67:83]==TOKEN
                        assert p[115:-1]==bytes(0 if self.version==32 else 234)
                        if self.refuse is not None:
                            conn.sendall(frame(5,struct.pack('!H',self.refuse)));return
                        if self.malformed:
                            conn.sendall(b'\x00\x0c');return
                        reply=frame(4,struct.pack('!IH',42,1))
                    elif kind==15:reply=fragments(False,self.version)
                    elif kind==13:reply=fragments(True,self.version)
                    elif kind==18:
                        assert len(p)==8
                        return
                    else:raise AssertionError('admission-only tool emitted unsafe kind '+str(kind))
                    # Fragmentation across header, data and message boundaries.
                    for off in range(0,len(reply),257):conn.sendall(reply[off:off+257])
        except (ConnectionResetError,BrokenPipeError):pass
        except BaseException as exc:self.errors.append(exc)


class AdmissionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory(ignore_cleanup_errors=True)   # Windows keeps the loaded DLL locked until the process ends
        cls.lib=build(ROOT,Path(cls.tmp.name))

    @classmethod
    def tearDownClass(cls):cls.tmp.cleanup()

    def test_off_never_touches_network_or_library(self):
        with (patch.object(cp.socket,'socket',side_effect=AssertionError('network')),
              patch.object(cp.C,'CDLL',side_effect=AssertionError('load'))):
            r=cp.run(host='bad',port=-1,library=Path('absent'))
        self.assertEqual(r['event'],'disabled');self.assertFalse(r['query_attempted'])

    def test_real_udp_tcp_native_C_admission(self):
        with Peer(wrong_nonce=True) as p:
            r=cp.run(crossplay=True,port=p.port,library=self.lib,timeout=2)
        self.assertEqual(r['event'],'admitted',r)
        self.assertEqual(p.requests,[12,15,13,18])
        self.assertTrue(r["leave_sent"])
        self.assertTrue(r['admission_succeeded'])
        self.assertFalse(r['precache_sent']);self.assertFalse(r['loaded_sent'])
        self.assertFalse(r['gameplay_accepted'])
        self.assertNotIn(TOKEN.hex(),json.dumps(r));self.assertNotIn('token',json.dumps(r))

    def test_Chupathingy_v32_actual_layout_not_spoofed(self):
        with Peer(version=32) as p:
            r=cp.run(crossplay=True,port=p.port,library=self.lib,timeout=2)
        self.assertEqual(r['event'],'admitted',r)
        self.assertEqual(r['network_version'],32)
        self.assertEqual(p.requests,[12,15,13,18])
        self.assertFalse(r['loaded_sent'])
        self.assertFalse(r['gameplay_accepted'])

    def test_wrong_version_no_TCP_join(self):
        with Peer(version=40) as p:r=cp.run(crossplay=True,port=p.port,library=self.lib,timeout=1)
        self.assertFalse(r['join_attempted']);self.assertEqual(p.requests,[])
        self.assertEqual(r['event'],'failed')

    def test_capacity_is_not_current_occupancy(self):
        with Peer(maximum=128) as p:r=cp.run(crossplay=True,port=p.port,library=self.lib,timeout=1)
        self.assertFalse(r['join_attempted']);self.assertEqual(p.requests,[])

    def test_refusal_code_preserved(self):
        with Peer(refuse=13) as p:r=cp.run(crossplay=True,port=p.port,library=self.lib,timeout=1)
        self.assertEqual(r['rejection_code'],13,r)
        self.assertFalse(r['admission_succeeded']);self.assertEqual(p.requests,[12])

    def test_malformed_stream_fails(self):
        with Peer(malformed=True) as p:r=cp.run(crossplay=True,port=p.port,library=self.lib,timeout=1)
        self.assertEqual(r['event'],'failed');self.assertFalse(r['gameplay_accepted'])

    def test_fresh_explicit_reconnect(self):
        for _ in range(3):
            with Peer() as p:r=cp.run(crossplay=True,port=p.port,library=self.lib,timeout=2)
            self.assertEqual(r['event'],'admitted',r)

    def test_public_or_non_ipv4_rejected(self):
        for ip in ('8.8.8.8','224.0.0.1','0.0.0.0','169.254.1.1','::1','localhost'):
            with self.subTest(ip=ip),self.assertRaises(ValueError):cp.endpoint(ip,5150,True)

    def test_private_requires_explicit_lan(self):
        for ip in ('10.1.2.3','172.16.0.3','192.168.1.2'):
            with self.assertRaises(ValueError):cp.endpoint(ip,5150,False)
            self.assertEqual(cp.endpoint(ip,5150,True),(ip,5150))

    def test_port_validation(self):
        for port in (0,65536,True,'5150'):
            with self.assertRaises(ValueError):cp.endpoint('127.0.0.1',port,False)

    def test_no_library_means_no_network(self):
        with (patch.object(cp.socket,'socket',side_effect=AssertionError('network')),
              self.assertRaises(FileNotFoundError)):
            cp.run(crossplay=True,library=Path(self.tmp.name)/'absent')

    def test_name_bounds(self):
        for name in ('','twelveletters','\n','λ'):
            with self.assertRaises(ValueError):cp.run(crossplay=True,library=self.lib,name=name)

    def test_boolean_required(self):
        with self.assertRaises(ValueError):cp.run(crossplay=1)

    def test_native_rejects_invalid_token(self):
        with self.assertRaises(ValueError):cp.Native(self.lib,'Player',b'bad')

    def test_native_destructor_idempotent(self):
        n=cp.Native(self.lib,'Player',TOKEN);n.close();n.close()

if __name__=='__main__':unittest.main()
