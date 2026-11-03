"""MULTIPLAYER disc exec images (docs/archive/multiplayer/MP_PORT_PLAN.md section 12; tracker F15; Parity review 2026-11-03).

The campaign binary and the MP binary hand over to each other with KOS arch_exec (kernel/arch/dreamcast/kernel/exec.c): the trampoline copies
length / 4 words to 0x8C010000 and jumps there. 1ST_READ.BIN on a self-boot CD-R is scrambled for the boot ROM, so each disc that is exec'd INTO carries a
plain copy: MP.BIN (disc 3, the single image) and HALO.BIN (disc 1, the single image). This writes that copy from the ELF the way
`sh-elf-objcopy -O binary` does (every PT_LOAD with file bytes, gaps zero filled, .bss not stored: KOS startup clears it) and checks what arch_exec needs:
  - the lowest loaded address and the entry point are 0x8C010000 (KOS utils/ldscripts/shlelf.xc LOAD_OFFSET; arch_exec's destination);
  - the length is a multiple of 32 (arch_exec copies length / 4 words: a tail under 4 bytes would be dropped; 32 keeps it cache-line whole), zero padded.
Run: python tools/mp_exec_image.py <elf> <out .BIN>"""
import struct
import sys
from pathlib import Path

LOAD_BASE = 0x8C010000
ALIGN = 32
EM_SH = 42


def exec_image(elf: bytes) -> bytes:
    """The plain exec image of an SH-4 ELF (little endian, ELF32), padded to ALIGN. ValueError when arch_exec could not run it."""
    if elf[:4] != b"\x7fELF" or elf[4] != 1 or elf[5] != 1:
        raise ValueError("not a little-endian ELF32")
    machine, = struct.unpack_from("<H", elf, 18)
    if machine != EM_SH:
        raise ValueError(f"e_machine {machine}, not SH ({EM_SH})")
    entry, phoff = struct.unpack_from("<II", elf, 24)
    phent, phnum = struct.unpack_from("<HH", elf, 42)
    segs = []
    for i in range(phnum):
        p_type, off, vaddr, _paddr, filesz = struct.unpack_from("<5I", elf, phoff + i * phent)
        if p_type == 1 and filesz:
            segs.append((vaddr, elf[off:off + filesz]))
    if not segs:
        raise ValueError("no loaded segment")
    lo = min(v for v, _ in segs)
    hi = max(v + len(d) for v, d in segs)
    if lo != LOAD_BASE:
        raise ValueError(f"lowest loaded address {lo:#x}, arch_exec loads at {LOAD_BASE:#x}")
    if entry != LOAD_BASE:
        raise ValueError(f"entry {entry:#x}, arch_exec jumps to {LOAD_BASE:#x}")
    out = bytearray(hi - lo)
    for v, d in segs:
        out[v - lo:v - lo + len(d)] = d
    out += bytes(-len(out) % ALIGN)
    check_image(bytes(out))
    return bytes(out)


def check_image(data: bytes) -> None:
    """The stager's assert on a staged MP.BIN / HALO.BIN."""
    if not data or len(data) % ALIGN:
        raise ValueError(f"exec image of {len(data)} B: not a non-empty multiple of {ALIGN}")


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    data = exec_image(Path(argv[0]).read_bytes())
    Path(argv[1]).write_bytes(data)
    print(f"mp_exec_image: {argv[1]} {len(data)} B ({len(data) // 2048 + (len(data) % 2048 > 0)} sectors), load {LOAD_BASE:#x}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
