"""One STUN Binding request (RFC 5389, plain UDP) to each public server the MP build may use (src/net/natpmp.h NAT_STUN_SERVERS), to confirm the numeric address
answers before it is pinned. Sends one 20 B datagram per resolved address, reads the XOR-MAPPED-ADDRESS, prints the server address and what it saw. It prints this PC's
public address: do not paste its output anywhere public."""
import os
import socket
import struct
import sys

COOKIE = 0x2112A442
SERVERS = (("stun.cloudflare.com", 3478), ("stun.l.google.com", 19302))


def ask(ip, port):
    txn = os.urandom(12)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(2.0)
    try:
        sock.sendto(struct.pack("!HHI", 1, 0, COOKIE) + txn, (ip, port))
        data, source = sock.recvfrom(512)
    except OSError as exc:
        return f"no answer ({exc})"
    finally:
        sock.close()
    if len(data) < 20 or data[8:20] != txn or struct.unpack_from("!I", data, 4)[0] != COOKIE:
        return f"bad reply, {len(data)} B from {source[0]}"
    at = 20
    while at + 4 <= len(data):
        kind, size = struct.unpack_from("!HH", data, at)
        if kind == 0x0020 and size >= 8 and data[at + 5] == 1:
            port_seen = struct.unpack_from("!H", data, at + 6)[0] ^ (COOKIE >> 16)
            addr = bytes(b ^ c for b, c in zip(data[at + 8:at + 12], struct.pack("!I", COOKIE)))
            return f"{len(data)} B, saw {socket.inet_ntoa(addr)}:{port_seen}"
        at += 4 + size + (-size & 3)
    return f"{len(data)} B, no XOR-MAPPED-ADDRESS"


def main():
    for name, port in SERVERS:
        try:
            ips = sorted({info[4][0] for info in socket.getaddrinfo(name, port, socket.AF_INET, socket.SOCK_DGRAM)})
        except OSError as exc:
            print(f"{name}: lookup failed ({exc})")
            continue
        for ip in ips:
            print(f"{name} {ip}:{port}: {ask(ip, port)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
