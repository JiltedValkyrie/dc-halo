# Directory fetch diagnostics - 2026-11-04

Source plus final SH-4 cost, feature/verify-diag from ba70b6b0. No policy fix, image,
live patch, restart, network probe or UI input. No runtime evidence yet: cause OPEN.
Error reporting and handshake budget unchanged until runtime row confirm cause.

## Requested rows

`DIR stage=<cfg|dns|connect|hs|verify|http|auth> tls=%d flags=%x http=%u ms_dns=%u ms_hs=%u ms_total=%u active=%d heap=%u phase=%u error=%d sys=%d ms_setup=%u ms_auth=%u`

`DIR read=%d now=%u sigtime=%u body=%zu rows=%u`

Fetch row emitted at directory_https completion before cleanup. DNS and handshake
milliseconds use actual monotonic start/end reads; failed handshake includes elapsed
time through failure. Total uses existing request start. active evaluates original
cancel/deadline predicate before cleanup. heap is mallinfo().fordblks, FREE BYTES,
Dreamcast only; host fixture defaults zero or explicitly supplies a constant test seam.
TLS result is last captured low-level return; HTTP/auth phases retain last TLS read
return. flags is numeric mbedTLS verify flags after handshake starts, otherwise zero.
HTTP zero means no parsed status. sys saves errno before timing/heap/log calls;
errno is observational and can be stale. No strerror or remote error strings.

Read row follows actual directory_dce_read, success or failure. now is the existing
trusted UTC supplied to parser. sigtime is parsed strictly from at most 15 header
characters into uint32; invalid, empty, overflow or missing input logs zero. Header
string is never printed. body is response byte count, rows is parser result count.
Neither row changes authentication, status acceptance, clocks, timeout or cancellation.

Fine phases: 1 request generation; 2 seed/clock; 3 certificate parse; 4 entropy-source
registration; 5 DRBG seed; 6 TLS defaults; 7 context setup; 8 hostname/pre-network
cancel check; 9 DNS; 10 socket; 11 nonblocking flags; 12 connect; 13 connect poll;
14 connect completion; 15 handshake; 16 certificate flags/deadline; 17 request format;
18 header write; 19 body write; 20 read; 21 HTTP parser; 22 signed response auth.
Early argument/allocation failures precede logging and return CONFIG/MEMORY, not VERIFY.

ms_setup: request start to DNS start (certificate parse, DRBG seed, TLS setup). ms_auth: signed response check. Added after the first guest row (ms_total 20471, only 13406 in DNS + handshake).

## Bounds and cost

One hard cap: eight rows TOTAL across fetch and read diagnostics per process lifetime.
Existing DIRPUB cap remains separate. Dreamcast reserves one byte with existing KOS
irq_disable/irq_restore on its single CPU; no I/O, heap query or logging while masked.
Host uses atomic compare/exchange. No reset command, per-frame output, payload bodies,
raw packets, endpoint values, identities, seeds, keys, signatures, nonces or tickets.

OFF fetch/runtime stripped optimized objects exactly match parent after final format
changes. No OFF resident, heap, stack, VRAM or AICA delta. No new reply/job fields.
ON counter: target one byte; no host-only figure applies to target.

Final SH-4 cost (kos-cc, real directory rule, -fstack-usage; b11 objects relinked, measured):

| Item | OFF | ON | Delta |
|---|---|---|---|
| ELF text | 2479480 | 2481016 | +1536 B (includes publisher +381 B object text) |
| ELF data / BSS | 16852 / 1755060 | same | 0 (counter 1 B absorbed by alignment) |
| directory_fetch.o text / BSS | 2784 / 0 | 3905 / 1 | +1121 / +1 |
| directory_runtime.o text | 6428 | 6452 | +24 |
| directory_publish.o text | 2131 | 2512 | +381 |
| directory_https frame | 1204 | 1224 | +20 B (nominal 24 locals) |
| fetch_dce frame | 1168 | 1172 | +4 B (reply field) |
| fetch diagnostic frame / read frame | none | 104 / 40 | leaf of done path, plus printf callee (not sized) |

Worker stack 32 KiB, peak not measured. fetch_dce + directory_https grow 24 B total. Job/reply heap,
VRAM, AICA 0. Publisher job +8 B heap only when publisher live (source count, not measured).

OFF identity: 12 directory objects with -DSERIAL_VERBOSE=0, debug stripped, byte-equal b11 objects.

Build setting: mk/directory.mk now take -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE) and the MP serial stamp,
same value as menu_net.o. Before: directory units 0 while menu_net.o 1 in PARITYTEST image. TRAP: b11
build script asserts directory units 0; b12 script must drop that assert. ON also enable DIRPUB rows.

Eight-row cap is per boot, success rows count: each good Find Games spend 2. Cold boot, then first search.

## Focused evidence

- Retained 31 actual-fetch scenarios ? OFF / ON / ASAN+UBSAN PASS. Return codes,
  request state, close/free counts and request-wire hashes match across modes.
- Setup failures, fatal handshake, verify flags, formatting, write/read failure,
  HTTP403, auth failure, generation/entropy, cancellation/deadline, WANT_READ/WRITE,
  fragmented HTTP, success and lifetime cap covered. Timing mocks assert DNS5ms,
  handshake7ms, deadline duration; active/heap/fixed-stage/error formats asserted.
- Actual runtime read success/failure logging plus cancellation/refresh/drain/select
  fixture PASS strict and ASAN/UBSAN.
- 32 threads ?100 paired fetch/read emissions: exactly eight rows total. Numeric
  signature-time tests cover valid, malformed, overflow, bounded-long and null input.
- OFF fetch/runtime stripped object identity PASS with final production code.
- Prior unchanged HTTP/seed280 checks and request/worker lifetime PASS retained.
- Fixture libc renaming plus disabled fortify prevents library redirect/interceptor
  bypass of mocked failures. No active sockets or network requests in tests.

Campaign55/MP15 unchanged. Tracker handoff: directory qualification remains CODED/OPEN.
Source frozen after requested row-format update; stop pending parent/user review.
