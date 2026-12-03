"""Delta Peer byte vectors and a small reference codec, from the pinned Chupathingy spec (docs/archive/multiplayer/DELTA_SPEC_PIN.md).

The hex blocks are the spec's own golden packets (peer.md "Examples", HEAD 93e5a61c), written by Chupathingy's code. Our client has no Delta Peer yet:
this module is the oracle the C implementation is compared with (header, HELLO, WELCOME, ROSTER, LEGACY, BYE, and the advertisement tag).
Little-endian throughout (peer.md "Wire format").
"""
import struct

SESSION = 0x1234ABCD
MAGIC = b"DP"
T_HELLO, T_WELCOME, T_LEGACY, T_ROSTER, T_BYE, T_PROFILE = 1, 2, 3, 4, 5, 6

def hx(*parts):
    return bytes.fromhex("".join(parts).replace(" ", ""))


HDR = "4450 01 {kind:02x} {length:02x}00 0000 cdab3412"
GOLDEN = {
    "hello_port": hx(HDR.format(kind=1, length=0x24), "01000000 2c00 02 0c ffffffff 1101000008100300 6e36342d706f727420302e31 00000000"),
    "welcome": hx(HDR.format(kind=2, length=0x28), "dfedfb03 01000000 2c00 ff 0c 0c000000 03010280 80800c00 302e392e3220736572766572 03000000"),
    "roster": hx(HDR.format(kind=4, length=0x54), "01000000 08 000000 02 000000",
                 "01030000 01000000 0301008080800c00 00000000", "00" * 16,
                 "02030000 01000000 1101000008100300 00000000", "00" * 16),
    "legacy_major2": hx("4450 02 03 0000 0000 cdab3412"),
    "bye": hx("4450 01 05 0000 0000 cdab3412"),
    # the 26 reserved bytes of a dedicated server's advertisement: 44, flags 05 (netcode + dedicated), tag layout 1, wire chupa-44b, oldest chupa-28a
    "advert_tag": hx("2c00 05 00", "00" * 13, "444c 01 01 2c62 1c61 9e"),
    # a port host's (layout 2, project 2 Content Evolved, project version 3)
    "advert_project": hx("2c00 01 00", "00" * 13, "444c 01 02 02 0300 00 af"),
}


def header(kind, payload_len, major=1, session=SESSION):
    return MAGIC + struct.pack("<BBHHI", major, kind, payload_len, 0, session)


def parse_header(data):
    """(major, type, payload_len, session) or None: magic 'DP', reserved 0, payload length = size less 12 exactly (peer.md)."""
    if len(data) < 12 or data[:2] != MAGIC:
        return None
    major, kind, length, reserved, session = struct.unpack_from("<BBHHI", data, 2)
    if reserved or length != len(data) - 12 or not session:
        return None
    return major, kind, length, session


def hello(capabilities, legacy_number, machine, build, table_serial, platform_key, modes=0, session=SESSION):
    """HELLO payload: caps (4), legacy number (2), machine (1), build length (1, at most 31), table serial (4), platform key (8), build, modes (4)."""
    text = build.encode("ascii")
    assert len(text) <= 31 and len(platform_key) == 8
    body = struct.pack("<IHBBI", capabilities, legacy_number, machine, len(text), table_serial) + platform_key + text + struct.pack("<I", modes)
    return header(T_HELLO, len(body), session=session) + body


def advert_check(reserved26):
    """peer.md "The tag": byte 25 = 0xA5 xor the eight bytes (17..24) before it."""
    c = 0xA5
    for b in reserved26[17:25]:
        c ^= b
    return c


def advert_tag(reserved26):
    """('wire', number, letter, oldest number, oldest letter) | ('project', project, version) | None, by peer.md "The tag" (layouts 1 and 2 only; a bad tag is None)."""
    if len(reserved26) != 26 or reserved26[17:19] != b"DL" or reserved26[25] != advert_check(reserved26):
        return None
    layout = reserved26[20]
    if layout == 1:
        n, letter, on, oletter = reserved26[21:25]
        if n < 1 or on < 1 or not (97 <= letter <= 122) or not (97 <= oletter <= 122) or (on, oletter) > (n, letter):
            return None
        return ("wire", n, chr(letter), on, chr(oletter))
    if layout == 2:
        project = reserved26[21]
        if project < 2:
            return None
        return ("project", project, struct.unpack_from("<H", reserved26, 22)[0])
    return None
