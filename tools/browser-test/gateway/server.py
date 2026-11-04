"""Loopback-only authenticated lease/WS adapter. TLS and tester auth live upstream.

No arbitrary destination request API. Configure one private two-browser room OR
one numeric native-game endpoint in the trusted launcher environment.
"""
import asyncio
import base64
import hashlib
import hmac
import ipaddress
import json
import os
import re
import secrets
import signal
import socket
import struct
import time
from dataclasses import dataclass
from directory_catalog import CatalogVerifier, control_snapshot, fetch_catalog_async, strict_object
from enrollment import EnrollmentRelay, EnrollmentError

PREFIX = '/api/guest-network'
MAX_FRAME = 1514
MAX_HTTP = 8192
MAX_LEASE_SECONDS = 600
HEARTBEAT_SECONDS = 25


def now_ms():
    return int(time.time()*1000)


@dataclass
class Lease:
    token: str
    session: str
    expires: int
    index: int
    mode: str
    port: int
    process: object
    socket: object = None
    heartbeat_pings: int = 0
    heartbeat_pongs: int = 0
    consumed: bool = False
    closing: bool = False
    native_host: str = None
    control_fd: int = -1
    control_generation: int = 0
    advertised_endpoint: object = None

    def public(self):
        router = f'10.77.{self.index}.2'
        return dict(lease=self.token, expiresAt=self.expires, guestIPv4=f'10.77.{self.index}.15',
                    routerIPv4=router, netmask='255.255.255.0', mode='native' if self.mode=='native' else 'dce',
                    role=self.mode,
                    advertisedEndpoint=self.advertised_endpoint,
                    joinEndpoint=(dict(host=self.native_host or router, port=self.port)
                                  if self.mode in ('peer','native') else None),
                    websocketPath=f'{PREFIX}/{self.token}')


class GatewayServer:
    def __init__(self, binary, secret, mode='room', native_host=None, native_port=5150,
                 directory_host=None, directory_ip=None, directory_verify_key=None,
                 directory_private_lan_cidrs=(),game_host=None,enrollment=None):
        if len(secret) < 32:
            raise ValueError('bridge secret must contain at least 32 characters')
        if mode not in ('room', 'native'):
            raise ValueError('mode must be room or native')
        if mode == 'native':
            addr = ipaddress.IPv4Address(native_host)
            if addr.is_loopback or addr.is_link_local or addr.is_multicast or addr.is_unspecified:
                raise ValueError('native endpoint must be explicit unicast')
        self.binary, self.secret, self.mode = binary, secret, mode
        self.native_host, self.native_port = native_host, native_port
        self.game_host=None
        if game_host:
            if mode!='room' or len(game_host)!=4 or any(value is None for value in game_host):
                raise ValueError('host_mapping_requires_all_four_pins_in_room_mode')
            bind_ip,bind_port,advertised_ip,advertised_port=game_host
            for value in (bind_ip,advertised_ip):
                address=ipaddress.IPv4Address(value)
                if address.is_loopback or address.is_link_local or address.is_multicast or address.is_unspecified or address.is_reserved or address in ipaddress.IPv4Network('10.77.0.0/16'):
                    raise ValueError('host_mapping_requires_unicast_non_guest_addresses')
            bind_port=int(bind_port);advertised_port=int(advertised_port)
            if not 1<=bind_port<=65535 or not 1<=advertised_port<=65535:
                raise ValueError('invalid_host_mapping_port')
            self.game_host=(bind_ip,bind_port,advertised_ip,advertised_port)
        self.directory = None
        if any((directory_host,directory_ip,directory_verify_key)):
            if (not directory_host or len(directory_host)>253 or
                not re.fullmatch(r'[a-z0-9](?:[a-z0-9-]*[a-z0-9])?(?:\.[a-z0-9](?:[a-z0-9-]*[a-z0-9])?)+',directory_host) or
                any(len(label)>63 for label in directory_host.split('.')) or
                not directory_verify_key or not re.fullmatch('[0-9a-f]{64}',directory_verify_key)):
                raise ValueError('directory requires fixed hostname, IPv4 and separate pinned public key')
            addr=ipaddress.IPv4Address(directory_ip)
            if addr.is_loopback or addr.is_link_local or addr.is_multicast or addr.is_unspecified or addr in ipaddress.IPv4Network('10.77.0.0/16'):
                raise ValueError('directory IPv4 must be explicit unicast outside guest network')
            # Public signing key is a configuration pin, verified by the guest client;
            # forwarding encrypted TLS does not verify signed application responses.
            self.directory=(directory_host,str(addr),directory_verify_key)
        self.verifier=CatalogVerifier(directory_verify_key,directory_private_lan_cidrs) if self.directory else None
        self.enrollment=enrollment
        if enrollment and self.directory and enrollment.master_public[8:]!=directory_verify_key:
            raise ValueError('enrollment master must match configured DCE directory master')
        self.catalog=[]
        self.catalog_time=0
        self.catalog_task=None
        self.leases = {}
        self.lock = asyncio.Lock()
        self.tasks = set()
        self.connections = 0

    def task(self, coro):
        task = asyncio.create_task(coro)
        self.tasks.add(task)
        task.add_done_callback(self.tasks.discard)
        return task

    async def close_lease(self, lease):
        if lease.closing:
            return
        lease.closing = True
        self.leases.pop(lease.token, None)
        if lease.mode == 'host':
            for other in list(self.leases.values()):
                if other.mode == 'peer':
                    await self.close_lease(other)
        if lease.socket:
            lease.socket.close()
        process = lease.process
        if lease.control_fd>=0:
            os.close(lease.control_fd)
            lease.control_fd=-1
        if process.stdin:
            process.stdin.close()
        try:
            await asyncio.wait_for(process.wait(), 2)
        except asyncio.TimeoutError:
            process.kill()
            await process.wait()

    async def update_catalog(self,endpoints):
        self.catalog=endpoints
        for lease in list(self.leases.values()):
            if lease.control_fd<0 or lease.closing:
                continue
            try:
                lease.control_generation+=1
                message=control_snapshot(lease.control_generation,endpoints)
                if os.write(lease.control_fd,message)!=len(message):
                    raise OSError('incomplete_control_write')
            except (OSError,ValueError):
                await self.close_lease(lease)

    async def refresh_catalog_once(self):
        try:
            body,headers=await fetch_catalog_async(*self.directory[:2])
            endpoints=self.verifier.verify(body,headers)
            stamp=int(headers['Signature-Time'])
            if stamp<self.catalog_time:
                raise ValueError('catalog_time_rollback')
            self.catalog_time=stamp
            await self.update_catalog(endpoints)
        except (OSError,ValueError,asyncio.TimeoutError):
            await self.update_catalog([])

    async def refresh_catalog(self):
        try:
            while self.leases:
                await self.refresh_catalog_once()
                await asyncio.sleep(10)
        finally:
            self.catalog_task=None

    async def watch(self, lease):
        # Helper stderr contains metadata counters only. Never forward auth/packets.
        async def read_log():
            while await lease.process.stderr.readline():
                pass
        log = asyncio.create_task(read_log())
        try:
            await asyncio.wait_for(lease.process.wait(), max(.001,(lease.expires-now_ms())/1000))
        except asyncio.TimeoutError:
            pass
        finally:
            await self.close_lease(lease)
            await log

    async def create(self, session, expiry):
        async with self.lock:
            for lease in self.leases.values():
                if lease.session == session:
                    return lease
            if len(self.leases) >= 2:
                raise ValueError('room_full')
            index = 1 if not self.leases else 2
            mode = 'native' if self.mode == 'native' else ('host' if index == 1 else 'peer')
            if mode == 'host':
                # Bind is checked again by libslirp; a race fails lease creation.
                if self.game_host:
                    port=self.game_host[1]
                else:
                    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as probe:
                        probe.bind(('127.0.0.1',0)); port = probe.getsockname()[1]
            elif mode == 'peer':
                host = next((l for l in self.leases.values() if l.mode == 'host'), None)
                if not host:
                    raise ValueError('host_unavailable')
                port = host.port
                expiry = min(expiry,host.expires)
            else:
                port = self.native_port
            dest = self.native_host if mode == 'native' else f'10.77.{index}.2'
            if mode=='peer' and self.game_host:
                dest=self.game_host[0]
            ttl = max(1,min(MAX_LEASE_SECONDS,(expiry-now_ms())//1000))
            args=[self.binary,mode,str(index),dest,str(port),str(ttl)]
            if self.directory:
                args.extend(self.directory[:2])
            control_read,control_write=(-1,-1)
            child_env={'LANG':'C','PATH':'/usr/bin:/bin'}
            if mode=='host' and self.game_host:
                child_env['HALO_GATEWAY_HOST_BIND_IP']=self.game_host[0]
            if self.directory:
                control_read,control_write=os.pipe()
                os.set_blocking(control_write,False)
                child_env['HALO_GATEWAY_CONTROL_FD']=str(control_read)
            try:
                process = await asyncio.create_subprocess_exec(*args,
                    stdin=asyncio.subprocess.PIPE,stdout=asyncio.subprocess.PIPE,stderr=asyncio.subprocess.PIPE,
                    limit=24*1024, env=child_env,pass_fds=(control_read,) if control_read>=0 else ())
            except BaseException:
                if control_write>=0:
                    os.close(control_write)
                raise
            finally:
                if control_read>=0:
                    os.close(control_read)
            try:
                line = await asyncio.wait_for(process.stderr.readline(),2)
                if not line.startswith(b'READY '):
                    raise ValueError('helper_unavailable')
            except BaseException:
                if control_write>=0:
                    os.close(control_write)
                if process.returncode is None:
                    process.kill()
                await process.wait()
                raise
            lease = Lease(secrets.token_urlsafe(32),session,min(expiry,now_ms()+ttl*1000),index,mode,port,process)
            lease.native_host = self.native_host
            if mode=='host' and self.game_host:
                lease.advertised_endpoint=dict(host=self.game_host[2],port=self.game_host[3])
            if mode=='peer' and self.game_host:
                # Peer joins directly to this host interface, not loopback alias.
                lease.native_host=self.game_host[0]
            lease.control_fd=control_write
            self.leases[lease.token] = lease
            if self.directory:
                lease.control_generation=1
                try:
                    message=control_snapshot(1,self.catalog)
                    if os.write(control_write,message)!=len(message):
                        raise OSError('incomplete_control_write')
                except (OSError,ValueError):
                    await self.close_lease(lease)
                    raise ValueError('control_unavailable')
                if self.catalog_task is None:
                    self.catalog_task=self.task(self.refresh_catalog())
            self.task(self.watch(lease))
            return lease

    async def response(self, writer, status, value):
        data = b'' if status.startswith('204 ') else json.dumps(value,separators=(',',':')).encode()
        writer.write(f'HTTP/1.1 {status}\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: {len(data)}\r\n\r\n'.encode()+data)
        await asyncio.wait_for(writer.drain(),1)

    async def heartbeat(self, lease, send, *, sleep=asyncio.sleep, clock=now_ms):
        # RFC6455 control traffic only: never inject Ethernet or extend a lease.
        while not lease.closing:
            await sleep(HEARTBEAT_SECONDS)
            if lease.closing or clock() >= lease.expires:
                return
            await send(b'', 9)
            lease.heartbeat_pings = min(24, lease.heartbeat_pings + 1)

    async def websocket(self, reader, writer, lease, headers):
        key = headers.get('sec-websocket-key','')
        try:
            if len(base64.b64decode(key,validate=True)) != 16:
                raise ValueError()
        except ValueError:
            await self.response(writer,'400 Bad Request',{'error':'bad_websocket'})
            return
        if (headers.get('sec-websocket-version') != '13' or
            'upgrade' not in [p.strip().lower() for p in headers.get('connection','').split(',')] or
            lease.consumed or lease.closing):
            await self.response(writer,'409 Conflict',{'error':'bridge_unavailable'})
            return
        lease.consumed = True
        lease.socket = writer
        accept = base64.b64encode(hashlib.sha1((key+'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest())
        writer.write(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: '+accept+b'\r\n\r\n')
        await writer.drain()
        writer.transport.set_write_buffer_limits(high=48*1024,low=16*1024)
        lease.process.stdin.transport.set_write_buffer_limits(high=48*1024,low=16*1024)
        send_lock = asyncio.Lock()

        async def ws_send(payload,opcode=2):
            async with send_lock:
                n=len(payload)
                head=bytes([0x80|opcode,n]) if n<126 else bytes([0x80|opcode,126])+struct.pack('!H',n)
                writer.write(head+payload)
                await asyncio.wait_for(writer.drain(),1)

        async def from_browser():
            epoch=time.monotonic(); count=0
            while not lease.closing:
                a,b=await reader.readexactly(2)
                opcode=a&15; n=b&127
                if a&0x70 or not a&0x80 or not b&0x80 or opcode not in (2,8,9,10) or n==127:
                    raise ValueError('invalid_ws_frame')
                if n==126:
                    n=struct.unpack('!H',await asyncio.wait_for(reader.readexactly(2),1))[0]
                    if n<126:
                        raise ValueError('noncanonical_ws_length')
                if n>MAX_FRAME or (opcode!=2 and n>125) or (opcode==2 and n<14):
                    raise ValueError('invalid_ws_size')
                mask=await asyncio.wait_for(reader.readexactly(4),1)
                raw=await asyncio.wait_for(reader.readexactly(n),1)
                payload=bytes(v^mask[i%4] for i,v in enumerate(raw))
                now=time.monotonic()
                if now-epoch>=1:
                    epoch,count=now,0
                count+=1
                if count>1000:
                    raise ValueError('rate_limit')
                if opcode==8:
                    if n==1:
                        raise ValueError('bad_close')
                    await ws_send(b'',8)
                    return
                if opcode==9:
                    await ws_send(payload,10)
                elif opcode==10:
                    # Bounded received-control counter, not proof of a matching Ping.
                    lease.heartbeat_pongs = min(24, lease.heartbeat_pongs + 1)
                elif opcode==2:
                    if payload[12:14] not in (b'\x08\x00',b'\x08\x06'):
                        raise ValueError('unsupported_ethernet')
                    lease.process.stdin.write(struct.pack('!H',n)+payload)
                    await asyncio.wait_for(lease.process.stdin.drain(),1)

        async def to_browser():
            while not lease.closing:
                prefix=await lease.process.stdout.readexactly(2)
                n=struct.unpack('!H',prefix)[0]
                if not 14<=n<=MAX_FRAME:
                    raise ValueError('invalid_helper_frame')
                payload=await asyncio.wait_for(lease.process.stdout.readexactly(n),1)
                await ws_send(payload)

        tasks=[asyncio.create_task(from_browser()),asyncio.create_task(to_browser()),
               asyncio.create_task(self.heartbeat(lease, ws_send))]
        try:
            await asyncio.wait(tasks,return_when=asyncio.FIRST_COMPLETED)
        finally:
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks,return_exceptions=True)
            await self.close_lease(lease)

    async def handle(self, reader, writer):
        if self.connections>=16:
            writer.close()
            return
        self.connections+=1
        try:
            raw=await asyncio.wait_for(reader.readuntil(b'\r\n\r\n'),3)
            if len(raw)>MAX_HTTP:
                raise ValueError('header_too_large')
            lines=raw.decode('ascii').split('\r\n')
            method,path,version=lines[0].split(' ')
            headers={}
            for line in lines[1:]:
                if not line:
                    continue
                name,value=line.split(':',1);name=name.lower()
                if name in headers or not re.fullmatch(r'[a-z0-9-]+',name):
                    raise ValueError('invalid_header')
                headers[name]=value.strip()
            session=headers.get('x-halo-session','')
            if (not hmac.compare_digest(headers.get('x-halo-bridge-key',''),self.secret) or
                not re.fullmatch('[0-9a-f]{64}',session)):
                await self.response(writer,'403 Forbidden',{'error':'forbidden'});return
            expiry=int(headers.get('x-halo-session-expires','0'))
            if expiry<=now_ms()+1000:
                await self.response(writer,'403 Forbidden',{'error':'session_expired'});return
            if version!='HTTP/1.1' or headers.get('transfer-encoding'):
                raise ValueError('unsupported_http_framing')
            enrollment=re.fullmatch(r'/api/device-enrollment/(config|challenge|register)',path)
            if enrollment:
                if method!='POST' or headers.get('upgrade'):
                    await self.response(writer,'405 Method Not Allowed',{'error':'method'});return
                if self.enrollment is None:
                    await self.response(writer,'503 Service Unavailable',{'error':'enrollment_unavailable'});return
                length=headers.get('content-length','0')
                if not re.fullmatch('[0-9]{1,3}',length) or int(length)>512:
                    raise ValueError('invalid_enrollment_size')
                action=enrollment[1]
                raw=await asyncio.wait_for(reader.readexactly(int(length)),1)
                body=None
                if action=='config':
                    if raw:raise ValueError('empty_body_required')
                else:
                    if headers.get('content-type','').split(';')[0].strip().lower()!='application/json':
                        raise ValueError('json_required')
                    body=json.loads(raw.decode('utf-8'),object_pairs_hook=strict_object)
                operation=asyncio.create_task(self.enrollment.handle(action,session,expiry,body))
                disconnected=asyncio.create_task(reader.read(1))
                try:
                    done,_=await asyncio.wait((operation,disconnected),return_when=asyncio.FIRST_COMPLETED)
                    if disconnected in done:
                        return
                    try:
                        value=operation.result()
                        await self.response(writer,'200 OK',value)
                    except EnrollmentError as exc:
                        reasons={400:'Bad Request',403:'Forbidden',409:'Conflict',429:'Too Many Requests',
                                 502:'Bad Gateway',503:'Service Unavailable',504:'Gateway Timeout'}
                        await self.response(writer,f'{exc.status} {reasons[exc.status]}',{'error':'enrollment_refused'})
                finally:
                    operation.cancel();disconnected.cancel()
                    await asyncio.gather(operation,disconnected,return_exceptions=True)
                return
            if headers.get('content-length','0')!='0':
                raise ValueError('empty_body_required')
            if path==PREFIX and method=='POST':
                try:
                    lease=await self.create(session,min(expiry,now_ms()+MAX_LEASE_SECONDS*1000))
                except ValueError as exc:
                    await self.response(writer,'409 Conflict',{'error':str(exc)});return
                await self.response(writer,'201 Created',lease.public());return
            match=re.fullmatch(re.escape(PREFIX)+r'/([A-Za-z0-9_-]{43})',path)
            lease=self.leases.get(match[1]) if match else None
            if not lease or lease.session!=session or lease.expires<=now_ms():
                await self.response(writer,'404 Not Found',{'error':'lease_unavailable'});return
            if method=='DELETE':
                await self.close_lease(lease)
                await self.response(writer,'204 No Content',None)
            elif method=='GET' and headers.get('upgrade','').lower()=='websocket':
                await self.websocket(reader,writer,lease,headers)
            elif method=='GET':
                await self.response(writer,'200 OK',lease.public())
            else:
                await self.response(writer,'405 Method Not Allowed',{'error':'method'})
        except (ValueError,UnicodeError,asyncio.LimitOverrunError):
            try:
                await self.response(writer,'400 Bad Request',{'error':'bad_request'})
            except (ConnectionError,asyncio.TimeoutError):
                pass
        except (ConnectionError,asyncio.IncompleteReadError,asyncio.TimeoutError):
            pass
        finally:
            self.connections-=1
            writer.close()
            try:
                await writer.wait_closed()
            except ConnectionError:
                pass

    async def shutdown(self):
        for lease in list(self.leases.values()):
            await self.close_lease(lease)
        if self.catalog_task:
            self.catalog_task.cancel()
        if self.tasks:
            await asyncio.gather(*self.tasks,return_exceptions=True)


async def main():
    host_fields=tuple(os.environ.get(key) for key in ('HALO_GAME_BIND_IPV4','HALO_GAME_BIND_PORT',
                                                      'HALO_GAME_ADVERTISED_IPV4','HALO_GAME_ADVERTISED_PORT'))
    enrollment_fields=tuple(os.environ.get(key) for key in ('HALO_ENROLLMENT_URL','HALO_ENROLLMENT_TOKEN_FILE','HALO_ENROLLMENT_MASTER_KEY'))
    enrollment=None
    if any(enrollment_fields):
        if not all(enrollment_fields):raise ValueError('all private enrollment settings required')
        url,token_path,master=enrollment_fields
        if os.stat(token_path).st_mode&0o077:raise ValueError('operator token file must be mode0600')
        with open(token_path,encoding='ascii') as token_file:token=token_file.read(130).strip()
        enrollment=EnrollmentRelay(url,token,master)
    server=GatewayServer(os.environ['HALO_GATEWAY_BINARY'],os.environ['HALO_BRIDGE_SECRET'],
        os.environ.get('HALO_GATEWAY_MODE','room'),os.environ.get('HALO_NATIVE_HOST'),
        int(os.environ.get('HALO_NATIVE_PORT','5150')),os.environ.get('HALO_DIRECTORY_HOST'),
        os.environ.get('HALO_DIRECTORY_IPV4'),os.environ.get('HALO_DIRECTORY_VERIFY_KEY'),
        tuple(filter(None,os.environ.get('HALO_DIRECTORY_PRIVATE_LAN_CIDRS','').split(','))),
        host_fields if any(host_fields) else None,enrollment)
    listener=await asyncio.start_server(server.handle,'127.0.0.1',int(os.environ.get('HALO_GATEWAY_PORT','18106')),
                                       limit=MAX_HTTP,backlog=8)
    print('gateway listening on loopback; private proxy authentication required',flush=True)
    stop=asyncio.Event()
    loop=asyncio.get_running_loop()
    for sig in (signal.SIGTERM,signal.SIGINT):
        loop.add_signal_handler(sig,stop.set)
    try:
        async with listener:
            await stop.wait()
    finally:
        await server.shutdown()


if __name__=='__main__':
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
