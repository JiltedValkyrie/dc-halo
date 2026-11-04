# Admission read batching (2026-11-04)

CODED, no runtime speed acceptance. Manifest reader requests 8 KiB aligned reads;
CRC, cancellation and voluntary-yield callbacks retain their 2 KiB cadence.
Both worker kinds still sleep every 32 callbacks, at most 64 KiB CRC work.
Unconsumed bytes from a cancelled 8 KiB read are discarded. Blocking I/O latency
is not bounded; cancellation cannot interrupt an in-flight read.

KOS `kernel/arch/dreamcast/fs/fs_iso9660.c:685` already uses the aligned CD stream
for 2 KiB reads. This change reduces full-chunk stream requests four to one;
it does not enable a previously absent DMA path. CRC polynomial, byte order,
length checks, manifest contract and close/error precedence stay unchanged.
Native SHA-256 reads remain 2 KiB. No gameplay or OpenCE protocol changes.

## Cost and stack audit

Existing 16 KiB worker allocation retained. Heap allocation, BSS, VRAM and AICA
deltas: 0 B. Worker static state remains 40 B. Scoped SH-4 objects use the
recipe's worker/shared-reader `-O2` and native-content `-Os`:

| Object/config | Before text B | After text B | Delta B |
|---|---:|---:|---:|
| Worker, DC quiet | 3580 | 3140 | -440 |
| Worker, DC verbose | 4131 | 3695 | -436 |
| Worker, native quiet | 4199 | 3759 | -440 |
| Worker, native verbose | 4980 | 4541 | -439 |
| Native content reader | 4358 | 4238 | -120 |
| Shared read loop | 0 | 364 | +364 |
| DC quiet, combined | 3580 | 3504 | -76 |
| DC verbose, combined | 4131 | 4059 | -72 |
| Native quiet, combined | 8557 | 8361 | -196 |
| Native verbose, combined | 9338 | 9143 | -195 |

The shared TU removes duplicate read loops in the DC worker and native content
reader. A scoped relocatable link confirms exactly one 364 B
`net_manifest_read_open` definition and the combined totals above, with data
0 B / BSS 40 B unchanged. The MP build names the shared object exactly once;
campaign commands remain identical. No header fallback or second copy.
Final game ELF layout and runtime memory gates remain open.

The first reviewed candidate used an inline-header helper and grew combined
text. Its files/evidence were preserved before this revision. That first cost
table used `-O2` for native content; the recipe actually uses `-Os`. Even under
the original all-`-O2` comparison, shared-TU totals fall 160 B quiet / 159 B
verbose. This revision therefore supplies an actual offset under both scopes.

Naively enlarging the old inline array would exceed the worker stack:
KOS `fs_hnd_open` uses 4116 B and nests `fs_normalize_path` at 4132 B.
`net_manifest_read_open` is deliberately `noinline`: its 8 KiB buffer frame
starts after fopen returns and ends before fclose. Keep this boundary.

Compiled `-fstack-usage` values, bytes:

| Chain | Frames | Subtotal |
|---|---|---:|
| DC quiet read | data_read 20 + verify 788 + read_open 8264 | 9072 |
| DC verbose read | data_read 344 + verify 796 + read_open 8264 | 9404 |
| Native verbose manifest read | native_read 112 + content_verify 792 + read_open 8264 | 9168 |
| DC verbose open | data_read 344 + verify 796 + disc_fopen 44 + fopen_r 32 + fs_open 4 + fs_hnd_open 4116 + normalize 4132 | 9468 |
| Native SHA open, unchanged SHA buffer | native_read 112 + content_verify 792 + file_digest 2228 + disc_fopen 44 + fopen_r 32 + fs_open 4 + fs_hnd_open 4116 + normalize 4132 | 11460 |

Read-path callee frames audited separately: disc_fread 52, libc fread 8 +
fread_r 48 + refill 16 + sread 8, fs_read 4, iso_read 56, CD stream request 44,
thd_poll 32, thd_sleep 12, scheduler 52; no nested sector-size local arrays.
KOS directory lookup frame 336 B does not nest path normalization.
Verbose callbacks may nest printf 88, vfprintf 424, sbprintf 1180 and another
vfprintf 424: with callback 8 B, known subtotal 11528 B before stream flush.
These static observations support a rounded 12 KiB C-chain planning envelope
inside 16 KiB, leaving roughly 4 KiB for other callees/context. This is not a
measured high-water mark or a proof of every BIOS/error path; target stack
watermark, responsiveness and elapsed-time qualification remain mandatory.

## Checks

- 31 focused tests: 30 pass, one skip across reader, worker, native-stage and
  MP build-rule suites; actual POSIX
  worker runs four DC configurations and two native configurations. One
  Windows-only duplicate worker fixture skips on POSIX.
- Additional Windows privacy tests: 2 pass. Linux Git cannot consume the
  Windows worktree pointer; privacy was rerun on Windows rather than waived.
- CRC agrees with Python producer/zlib; changed bytes/length, missing file,
  malformed manifest, cancellation/reopen and worker join/reuse remain covered.
- New fault fixture checks actual 8192-byte/32-byte-aligned requests, empty and
  partial/exact boundaries through 65537 B, unchanged callback counts, at most
  2048 hashed bytes per callback, mid-buffer cancellation, short/no-EOF read,
  ferror after prior progress, missing open and close-error precedence.
- Fault fixture also passes ASan/UBSan. Native stage tests include strict,
  fast-math and ASan/UBSan. Four worker configurations, native content and
  shared reader compile for SH-4. No full build/image/boot performed.

Next gate: Lead integrate, then compare matched admission
elapsed time and actual stack high-water on a separately numbered candidate.
Retain existing session logs; request-count arithmetic is not a timing result.

Parity scoped source/cadence/build PASS for shared-TU revision: CRC/cancel/EOF
and both sleep batches preserved; noinline boundary essential; one MP-only
reader copy and measured negative code delta. Target watermark/BIOS/error-path/
elapsed gates remain open.
