"""The DCM music file the Dreamcast streams from the CD (src/musicstream.h): stereo signed 16-bit little endian PCM behind a header.

  DCM1: 'DCM1' | rate | loop byte | payload bytes                      (16 byte header, payload at byte 16)
  DCM2: 'DCM2' | rate | loop byte | payload bytes | data offset | zeros (payload on a disc sector: the header is padded to 2048 bytes)

Play order: byte 0 to the end, then from the loop byte again, for ever (the title music: intro once, then the theme; a loop byte of 0: the whole file).
The title music, the viewer's tracks are DCM2; the credits stay DCM1 (played once). src/musicstream.c dcm_parse is the reader; parse() here is its twin.
"""
import struct

RATES = (22050, 32000, 44100)
SECTOR = 2048
PAYLOAD_MAX = 100 * 1024 * 1024


def pack(pcm, rate, loop_byte=0, version=2):
    """The file bytes of a DCM1 or DCM2 for stereo PCM16 `pcm`."""
    if rate not in RATES:
        raise ValueError(f"rate {rate} is not one of {RATES}")
    if not pcm or len(pcm) % 4 or len(pcm) > PAYLOAD_MAX:
        raise ValueError("music needs a nonempty stereo PCM16 payload of at most 100 MiB")
    if loop_byte % 4 or not 0 <= loop_byte < len(pcm):
        raise ValueError("the loop byte must be a multiple of 4 inside the payload")
    if version == 1:
        return struct.pack("<4sIII", b"DCM1", rate, loop_byte, len(pcm)) + pcm
    if version == 2:
        head = struct.pack("<4sIIII", b"DCM2", rate, loop_byte, len(pcm), SECTOR)
        return head + bytes(SECTOR - len(head)) + pcm
    raise ValueError("version is 1 or 2")


def parse(data):
    """(version, rate, loop_byte, payload_bytes, data_offset) of a DCM file's bytes, with the same checks as src/musicstream.c dcm_parse."""
    if len(data) < 16:
        raise ValueError("short header")
    magic = data[:4]
    version = {b"DCM1": 1, b"DCM2": 2}.get(magic)
    if not version:
        raise ValueError("bad magic")
    rate, loop_byte, payload = struct.unpack_from("<III", data, 4)
    offset = 16
    if version == 2:
        if len(data) < 20:
            raise ValueError("short header")
        offset = struct.unpack_from("<I", data, 16)[0]
        if offset < SECTOR or offset % SECTOR or offset > 32 * SECTOR:
            raise ValueError("bad data offset")
    if rate not in RATES:
        raise ValueError("bad rate")
    if not payload or payload % 4 or payload > PAYLOAD_MAX:
        raise ValueError("bad payload size")
    if loop_byte % 4 or loop_byte >= payload:
        raise ValueError("bad loop byte")
    if len(data) != offset + payload:
        raise ValueError("file size is not data offset + payload")
    return version, rate, loop_byte, payload, offset
