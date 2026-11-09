# Perf and memory review: integration/staging (a206fe95) vs origin/staging

> Copy of the fork's performance and memory scan, 2026-11-09: a read-only review of the fork's integration branch at a206fe95 against staging c9ea6fce. Local paths, machine names and a token prefix are removed; findings and numbers are unchanged. Line numbers point at a206fe95. Where each finding stands in the PR series: [CROSSPLAY_PR_GUIDE_20261109.md](../CROSSPLAY_PR_GUIDE_20261109.md).

Scope: `git diff origin/staging...HEAD -- src mk` (50 files, +2,987 / -314), our added and changed lines with context. Read-only:
no build, no boot, no sh-elf-size. Every byte figure below is from the source (struct sizes, buffer sizes, comments that
state SH-4 sizes) unless it says **estimate**. No serial log of this commit was in scope, so the AGENTS.md memory gate
(LOADRAM, HEAP after load, VRAM LEDGER, UPFAIL) has **no measured line yet**: see "What a boot must show" at the end.

**Findings: 24 total: 2 should-fix, 9 consider, 13 fine.**

## Summary

- The default MP build (MP_OPENCE=0) barely changes: under ~1 KB of code (estimate) and a few bytes of .bss. One change
  reaches it with a real risk: the disc read tail guard (`src/discio.c`) can stream past end of file and hit the KOS
  tail hang it exists to avoid (should-fix S1).
- The crossplay builds grow by the v42 compact client: `opence_world_t` 5,248 -> 14,004 B (+8,756 B, heap, only during a
  native match, inside the 96 KB `mp_native_t` ceiling), `dce_compact.o` (estimate 8-12 KB text, roughly half of it encoders
  the client never calls), and the native match now **keeps the tag-name table resident** for the whole match (should-fix S2:
  unmeasured, campaign maps free 150-190 KB from it; MP maps fewer).
- Per-frame cost is small. The only new per-record loop in the match is the kind-100 object-state path: two linear
  128-slot scans per record (estimate 0.1-0.2 ms/frame at broadband rates).
- No new blocking I/O or TLS on the game thread. New disc/VMU/file work (XPPINS.CFG, VMU expiry read) runs on the existing
  workers. One timed mutex wait (up to 100 ms) on the menu thread.
- Release images print nothing per frame. All new per-frame or per-packet rows are under NET_MODEM_DIAG (default 0) or
  SERIAL_VERBOSE; the one release row (`crossplay: dropped host fact`) is once per check per match (at most 14).
- Modem uplink drops 4x (input and position every 4th tick). Estimate after the change: ~1.9 KB/s on the wire, over a
  1,440 B/s shaped line; coalescing the two datagrams saves ~0.5 KB/s (consider C4).
- Wins: the per-admission SHA-256 of tagindex.bin and weapons.bin is gone (verified at image build), the misaligned-read path
  streams everything but the last sector, the exact normalise uses `shz_inv_sqrtf`, and DISCONNECT is now bounded at 8 s.

## RAM / VRAM / AICA / code size by build profile

| Item | Default MP (MP_OPENCE=0) | Crossplay broadband (MP_OPENCE=1, WORLD_PROBE=1, CHUPATHINGY=1) | Crossplay modem (same + MP_XP_MODEM_PROFILE=1, so DIRECTORY_CONSOLE_SETUP=1) |
|---|---|---|---|
| Resident .bss/.data added | `menu_mp_opt_keep[MP_SET_COUNT]` (tens of B); `until` +4 B in setup result and view | + official pins 4 x 81 + 4 = 328 B + 1 B flag (`crossplay_official.c:7-8`) | same + `modem_told` 1 B in `opence_lobby_t` |
| Heap per match | 0 | `mp_native_t` +8,756 B (`opence_world_t` 5,248 -> 14,004 B, SH-4 figure from `opence_world.h:111-115`): `opence_compact_t` 2,448 + unit chains 16 x 72 = 1,152 + object chains 128 x 40 = 5,120 + counters ~36. Plus **tag names kept** (S2, unmeasured) | same |
| Heap, menu only | 0 | public list: unchanged pattern (rows 256 x ~168 B = ~43 KB job buffer, existing) | + ONLINE SETUP job: `calloc(console_t)` only while running, gated on 256 KB free (`directory_console_kos.c:22,219`), 32 KB worker stack (`:260`) |
| Stack added | 0 | game thread: `take_view` legacy buffers 1,024 + 64 + 1,056 B, one level of recursion (estimate up to ~4.4 KB worst); list worker +329 B (`crossplay_official.c:44`) | + 756 B build record once per match (`opence_transport.h:116`); list worker + `pinned[4]` ~672 B (estimate, row ~168 B) on a 32 KB stack |
| VRAM | 0 (the `cc_copy_texture` change only fixes a retry test, `level.c:2668`) | 0 | 0 |
| AICA | 0 | 0 | 0 |
| Code (text), estimate | < 1 KB: menu rows, DISCONNECTING card, `net_abort_bringup`, discio tail loop, bounded leave | + `dce_compact.o` 8-12 KB (encoders ~40-50 % of it, dead in the client, no `--gc-sections` in `mk/mp.mk`) + crossplay_official.o < 1 KB + world/distributed v42 paths ~3-4 KB + diag helpers ~0.6 KB unconditional | + `directory_console.o` + `directory_console_kos.o` (464 source lines) + ONLINE SETUP page; - nonce fallback removed |
| Probe-only test build (WORLD_PROBE=1, CHUPATHINGY=0) | n/a | `mp_native_t` sits inside `mp_run_t` (`level.c` mp_run_t), so +8,756 B on **every** match in that build, local ones too (C6) | n/a |

## Findings

| # | Severity | file:line | Issue | Cost estimate | Suggested fix |
|---|---|---|---|---|---|
| S1 | should-fix | src/discio.c:91-101 (MP ELF, every MP build) | The new tail path streams `want = n - done - end`, with `end` = the clamped absolute end mod 2048. When the read asks past EOF (the case the comment above names: models.pak's last 8 KiB), `n` is the request, not the bytes left, so the streamed `fread` overshoots and runs to EOF whenever the request is more than `end` (2017-2047 B) past EOF. The stream then ends on the under-32 B tail request that hangs KOS `iso_read` (F-MP-DISC-TAIL). By reading only; not reproduced. | A load hang (blocking, game thread) on a chunked reader's last chunk, e.g. an 8 KiB read with under ~6 KiB left in a file whose end falls in the last 31 B of a sector | Stream only up to the last sector boundary of the clamped end: `stream = floor_sector(end_abs) - (pos + done)` (0 if negative), then the cache path for the rest. Add the over-EOF case to the host test of the tail guard. |
| S2 | should-fix | src/level.c:37167 (crossplay builds) | `if (mp_mode != 3)` skips `asset_tag_names_drop` for a native match, so the tag index's string table stays resident for the whole match. This is new resident RAM with no offset and no measured number (AGENTS.md hard gate). | Campaign maps free 150-190 KB here (PERF_NOTES.md:2680); Blood Gulch / Hang Em High: unknown, estimate tens of KB. Reduces the >= 2 MiB after-load margin by that much in every crossplay match | Drop the names after the native load's by-name lookups (biped, globals) finish, or add those names to `tag_name_runtime`'s keep list so the drop still runs. Read the TAGNAMES and HEAP rows on both maps either way. |
| C1 | consider | src/net/opence_world.c:226-262 | Kind 100 (object states): each record scans all 128 slots for its chain (`:246-247`), then the legacy re-take calls `opence_world_find` (another 128-slot scan) per state. Units (kind 99) are also parsed three times (compact decode, legacy validate, `opence_player_state_take`). | ~256 x 32 B compares per record. At an estimated 600 records/s (broadband): ~150k iterations/s, ~0.1-0.2 ms/frame. Lower on the modem's slowed stream | Keep a `uint8_t slot_of[...]` (or a small hash) from the table index to the world slot, maintained in `change`/`destroy`, and pass the slot into the legacy path instead of a second find. |
| C2 | consider | src/net/dce_compact.c:276, 516, 774, 1107, 1345 | The verbatim server copy brings every encoder (`dce_change_encode`, `dce_state_encode`, `dce_unit_encode`, `dce_object_encode`, `dce_action_encode/decode`, `axes_pack`) into the client. Nothing calls them, and `mk/mp.mk` links without `-ffunction-sections`/`--gc-sections`. | Estimate 4-6 KB dead text in both crossplay builds | Upstream (the source of truth) add `#ifndef DCE_COMPACT_DECODE_ONLY` around the encoders and define it in the `dce_compact.o` rule, or build this one object with `-ffunction-sections` and link with `--gc-sections`. |
| C3 | consider | src/net/xp_tunnel.c:717-731, src/net/xp_route_kos.c:186-191, xp_tunnel.h stat fields | `xp_stream_diag` (a ~330 B format string) and `xp_route_stream_diag` are compiled in every crossplay build, but only the NET_MODEM_DIAG DCESTREAM row calls them. | Estimate 0.5-0.8 KB text; 24 B per tunnel; one counter add per packet (negligible) | Wrap both functions in `#if NET_MODEM_DIAG`. `xp_route_kos.o` already gets MP_FLAGS; the `xp_tunnel.o` rule (`mk/mp.mk`) gets no MP_FLAGS, so it needs the flag added. |
| C4 | consider | src/net/opence_level_reports.inc:132, src/net/opence_level_tick.inc:185 | Modem uplink: the input (60 B frame) and the position note (up to 128 B) go as two datagrams on every 4th tick. Each tunnel packet carries ~71 B of overhead (15 B header + 16 B tag + inner header + 28 B IP/UDP + PPP framing). Cadence is exact: both run inside `while (n->tick.due)`, so the PERF_PLAN tick-skip issue does not apply. | Estimate ~250 B x 7.5 Hz = ~1.9 KB/s, about 55 % overhead. Fits 3,360 B/s; over 1,440 B/s shaped | Send both in one OpenCE batch datagram (kind 16) when both are due: about 530 B/s less (~28 %). Check that the host takes a client batch first. |
| C5 | consider | src/net/opence_world.c:243-251 with opence_distributed.c:897 | A kind-100 record for an object with no world slot (capacity full, so `change` returned the soft CAPACITY) has `chain == NULL`. Its key is read and not kept, every delta for it sets `need_keys`, and the client asks for keys again while the object lives. | Server-side behaviour unverified. If a key request re-keys every chain: N objects x (key ~30 B - delta ~8 B) x 2 Hz. Estimate ~1.3 KB/s more downstream at N = 30, a whole shaped modem line | Do not ask for keys for an index the world could not place (count it as a drop instead), or keep a tiny overflow chain set. Low likelihood (128 slots, 2-player Slayer). |
| C6 | consider | src/net/opence_world.h:111-115; src/level.c mp_run_t / 47494 | +8,756 B per native match (heap, within 96 KB, checked against `sizeof(mp_native_t) + 2 MB` free before the match). In the probe-only build `mp_native_t` is embedded in `mp_run_t`, so every match grows by it, local ones included. | Crossplay: 8.6 KB less after-load headroom (unmeasured, see S2). Probe-only: +8.6 KB on every match | Read HEAP after load in a crossplay match on both maps. If the probe-only profile still ships to anyone, allocate `native` there as the POC does. Optional: object chains (5,120 B) only for state-bearing slots. |
| C7 | consider | src/net/opence_lobby.c:366-379 (NET_MODEM_DIAG only) | DCESTREAM: one row of up to ~570 B every 5 s during a match, printed on the game thread while it holds the route lock briefly. | ~54 ms serial block every 5 s (a 2-frame hitch at 30 Hz) in diag images. It disturbs the modem timing it is there to measure | Split it into a short transport row and a KCP row on alternate periods, or every 10-15 s, or buffer it and print at match end. |
| C8 | consider | src/net/opence_world.c:205-262 | `take_view` now holds `legacy[1024]`, `one[64]` and `legacy[1056]` in one frame and calls itself once for the legacy view, on the game thread. | Estimate 2.2 KB per frame, ~4.4 KB at peak (depends on how GCC packs the frames) | Move the two rewrite paths into their own `noinline` helpers, so only the path in use takes its buffer and the recursion frame stays small. Check the main thread stack with the existing stack row. |
| C9 | consider | src/net/directory_runtime.c:54-58 (called from menu_net.c `menu_online_act`, `online_begin`) | `directory_platform_disarm` takes `mutex_lock_timed(&seed_lock, 100)` on the game thread. | Up to a 100 ms menu stall on an A press while a worker holds the seed lock | Acceptable for a menu press. If it shows up, set a request flag that the worker clears under its own lock instead of waiting. |
| F1 | fine | src/net/opence_content_kos.c:26-66 | The per-admission software SHA-256 of tagindex.bin and weapons.bin (2 KB disc reads on the 16 KiB admission worker) is replaced by reading OCCT's stored hashes (64 B), checked at image build by net_version.py. | Saves a full read and hash of both files per JOIN (file sizes not in scope; on SH-4 software SHA-256 is on the order of 1-2 MB/s, estimate). Trust now rests on the disc image (see the security review) | None for perf. |
| F2 | fine | src/net/opence_distributed.c:319, 793 | The Newton step becomes `shz_inv_sqrtf` (FSRRA): SH4ZAM, an exact normalise, no libm. `dce_compact.c` uses `sqrtf` and constant divides, which become `fsqrt` and multiplies under the Makefile's `-ffast-math`; it is a verbatim server copy, so SH4ZAM cannot go in it (worth one comment line there, per the AGENTS.md "say so" rule). | 0 | None. |
| F3 | fine | src/net/crossplay_official.c:43-50, crossplay_provider.c:47 | XPPINS.CFG is read once, unbuffered, on the list worker (329 B stack), parsed into 328 B of .bss, with no heap and no retry. | 1 disc open per power-on | None. |
| F4 | fine | src/net/opence_level_reports.inc:132, opence_level_tick.inc:185 | The modem input and position cadence drops 30 -> 7.5 Hz. The 4-tick button history keeps presses. | Uplink about 4x lower (see C4) | None (C4 is the follow-up). |
| F5 | fine | src/net/xp_tunnel.c:15, 543 | Brokers connect only up to `broker_count` (fewer dead connects). PEER_MS goes 20 -> 30 s. | A dead peer is detected 10 s later (the line stays up 10 s longer on a dead host) | None. |
| F6 | fine | src/level.c:46648 (SERIAL_VERBOSE only) | Vehicle "ev" rows are capped at 8/s. | Worst case is still 8 x ~200 B = ~150 ms/s of serial in PARITYTEST images (it was unbounded) | A cap of 4 would halve it, optional. |
| F7 | fine | src/net/opence_world.c:16-21 | `soft()` prints once per check (14 sites) per world, in release. | At most 14 x ~50 B, ~4.7 ms each, once per match | None. It meets the once-guard rule. |
| F8 | fine | src/net/opence_level_tick.inc:191-203 | The postgame frame runs no simulation tick and sends no input. It only renders the report. | Lower CPU and uplink than a live frame | None. |
| F9 | fine | src/menu_draw.c:1820-1850 | The ONLINE SETUP page and hub value run three `snprintf` and a date conversion per menu frame. | Microseconds, menu only | None. |
| F10 | fine | src/net/menu_net.c:53, 527-540; opence_lobby.c:322; xp_route_kos.c:173 | DISCONNECT closes after 8 s whatever the workers do. Abandoned workers keep their heap until they end. Single job and route pointers mean no second TLS or route heap is taken meanwhile; `xp_route_start` reaps the old one. | A worker's heap (TLS job, route ~8 KB ring + KCP) can stay up to its own timeout after the close | None. |
| F11 | fine | src/level.c:2668 | `cc_copy_texture` no longer reads a retry time as VRAM bytes. `texture_for_scope` keeps the 1-per-TEX_READ_RETRY_MS throttle. | 0 | None. |
| F12 | fine | mk/directory.mk:55; directory_console_kos.c | The modem profile turns ONLINE SETUP on: heap only while it runs (256 KB gate). Console-setup builds also check the VMU before every public-list REFRESH, on the setup worker. | 0 in a match. One VMU read of latency per REFRESH (estimate 0.1-0.3 s, off the game thread) | None. |
| F13 | fine | src/net/opence_transport.h:116-125 | The modem sends one 756 B client build record per match, on the reliable stream, after ready. | ~0.23 s at 3,360 B/s, ~0.5 s at 1,440 B/s of uplink at match start, once | None. The size is fixed by OpenCE's record. |

## What a boot must show (gate lines missing today)

1. Crossplay match, Blood Gulch and Hang Em High (broadband, and modem if possible), DEBUG INFO VERBOSE or a PARITYTEST image:
   `TAGNAMES` (now absent for mp_mode 3: S2), `HEAP after load` >= 2 MiB, `LOADRAM`, `VRAM LEDGER` free >= 448 KiB,
   `Texture upload failed` 0 (UPFAIL 0).
2. Default MP local match: HEAP after load unchanged against origin/staging (only bytes moved).
3. `sh-elf-size` of `level.o`, `menu.o`, `menu_draw.o`, `menu_net.o`, `discio.o` default MP before/after, and `dce_compact.o`,
   `opence_world.o`, `opence_distributed.o`, `xp_tunnel.o` crossplay, to replace the code-size estimates above.
4. A host test of S1's case: a read starting sector-aligned, asking more than 2,048 B past an EOF that falls in the last 31 B of a sector.
