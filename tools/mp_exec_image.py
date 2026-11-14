"""MULTIPLAYER disc exec images (docs/archive/multiplayer/MP_PORT_PLAN.md section 12; tracker F15; Parity review 2026-11-03).

The campaign binary and the MP binary hand over to each other with KOS arch_exec (kernel/arch/dreamcast/kernel/exec.c): the trampoline copies
length / 4 words to 0x8C010000 and jumps there. 1ST_READ.BIN on a self-boot CD-R is scrambled for the boot ROM, so each disc that is exec'd INTO carries a
plain copy: MP.BIN (disc 3, the single image) and HALO.BIN (disc 1, the single image). This writes that copy from the ELF the way
`sh-elf-objcopy -O binary` does (every PT_LOAD with file bytes, gaps zero filled, .bss not stored: KOS startup clears it) and checks what arch_exec needs:
  - the lowest loaded address and the entry point are 0x8C010000 (KOS utils/ldscripts/shlelf.xc LOAD_OFFSET; arch_exec's destination);
  - the length is a multiple of 32 (arch_exec copies length / 4 words: a tail under 4 bytes would be dropped; 32 keeps it cache-line whole), zero padded.
Run: python tools/mp_exec_image.py <elf> <out .BIN>

F15.exec (the build): which plain images an image's data track carries, from its staged folder (exec_files: the image marker /image.bin, tools/stage_discs.py):
  - the single image of BOTH halves (marker single 1, content 3; GDemu / emulator): MP.BIN and HALO.BIN, the hop both ways with no prompt;
  - a release disc (marker single 0): HALO.BIN on the disc with a10 (disc 1, the way back from disc 3), MP.BIN on the disc with the MP maps (disc 3);
  - a single image of one half, or no marker: none (the menu says "... is not on this image").
  python tools/mp_exec_image.py --disc FOLDER OUTDIR [--campaign-elf ELF] [--mp-elf ELF]
writes those images into OUTDIR (the build's own output, rewritten each build) from the ELFs with the KOS build banner scrubbed (tools/scrub_build_identity.py,
in memory: the ELF on disk is left as it is), refuses a leak, and prints mkdcdisc's arguments for them (`-f OUTDIR/MP.BIN ...`, nothing when none)."""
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


MARKER_MAGIC = b"DCEIMG"   # tools/stage_discs.py image_marker, src/disc_swap.h disc_image_parse
CONTENT_BOTH = 3
MP_PROBE = "mpgame.bin"   # every staged MULTIPLAYER map folder has one (build_map.stage_map, mk/mp.mk mp-disc's check)


def exec_files(folder):
    """The plain images the image of the staged `folder` carries: [(name, "campaign" | "mp")], in a fixed order."""
    folder = Path(folder)
    try:
        marker = (folder / "image.bin").read_bytes()
    except OSError:
        return []
    if len(marker) != 16 or marker[:6] != MARKER_MAGIC or marker[6] != 1:
        return []
    single, content = marker[7], marker[8]
    if single:
        return [("MP.BIN", "mp"), ("HALO.BIN", "campaign")] if content == CONTENT_BOTH else []
    out = []
    if any(p.is_file() for p in folder.glob(f"*/{MP_PROBE}")):
        out.append(("MP.BIN", "mp"))
    if (folder / "a10" / "map.bin").is_file():
        out.append(("HALO.BIN", "campaign"))
    return out


def scrubbed_image(elf_path):
    """The plain image of the ELF at elf_path with the build banner scrubbed (in memory); ValueError on a leak left in it."""
    import scrub_build_identity as sbi
    data, _ = sbi.scrub(Path(elf_path).read_bytes())
    image = exec_image(data)
    left = sbi.leaks(image)
    if left:
        raise ValueError(f"{elf_path}: build identity left in the exec image: {left[:3]}")
    return image


def disc_files(folder, out_dir, elfs):
    """Write exec_files(folder) into out_dir from elfs {"campaign": path, "mp": path}; returns the mkdcdisc arguments."""
    args = []
    for name, which in exec_files(folder):
        elf = elfs.get(which)
        if not elf or not Path(elf).is_file():
            raise ValueError(f"{folder} needs {name} ({'the MULTIPLAYER ELF: make mp-elf' if which == 'mp' else 'the campaign ELF'}), and {elf or 'no ELF'} is not there")
        image = scrubbed_image(elf)
        out = Path(out_dir) / name
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(image)
        args += ["-f", out.as_posix()]
        print(f"mp_exec_image: {out.as_posix()} {len(image)} B ({-(-len(image) // 2048)} sectors) from {elf}", file=sys.stderr)
    return args


def disc_words(args):
    """#338: the Makefile reads this list word-split ($$(tr -d '\\r' < exec_files.txt)): a space in a path would split it, so none may have one"""
    for a in args:
        if not a or any(ch.isspace() for ch in a):
            raise ValueError(f"disc list argument {a!r} has a space (the Makefile splits the list on spaces)")
    return " ".join(args)


def main(argv):
    if argv and argv[0] == "--disc":
        rest = argv[1:]
        elfs = {}
        for flag, key in (("--campaign-elf", "campaign"), ("--mp-elf", "mp")):
            if flag in rest:
                i = rest.index(flag)
                elfs[key] = rest[i + 1] if i + 1 < len(rest) else ""
                del rest[i:i + 2]
        if len(rest) != 2:
            print(__doc__)
            return 2
        try:
            print(disc_words(disc_files(rest[0], rest[1], elfs)))
        except ValueError as e:
            print(f"mp_exec_image: {e}", file=sys.stderr)
            return 1
        return 0
    if len(argv) != 2:
        print(__doc__)
        return 2
    data = exec_image(Path(argv[0]).read_bytes())
    Path(argv[1]).write_bytes(data)
    print(f"mp_exec_image: {argv[1]} {len(data)} B ({len(data) // 2048 + (len(data) % 2048 > 0)} sectors), load {LOAD_BASE:#x}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
