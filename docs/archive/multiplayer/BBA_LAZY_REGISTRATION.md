# Lazy BBA registration correction

2026-11-04 source checkpoint; user authorized implementation with budget risks
raised in the final PR. Campaign55 / MP15 unchanged; runtime acceptance OPEN.

Pinned b8 source `src/main.c:56` uses `INIT_DEFAULT`. KOS `include/kos/init.h:53-56`
therefore leaves Ethernet registration pointers null. Actual b8 ELF contains
`net_init`, but neither `bba_init` nor `eth_init`. `net_init` scans registered
devices; it never registers BBA itself (`kernel/net/net_core.c:120-162`). Thus
emulator BBA configuration cannot repair this missing driver path.

`net_up_bba` now calls `bba_init` before stack startup. Failed detection can
retry on a later explicit open. Successful registration is remembered across
close/reopen, stack failure and DHCP failure. KOS
`kernel/arch/dreamcast/hardware/network/broadband_adapter.c:1083-1154` only
registers after successful detection; its earlier semaphore initialization
allocates no heap (`kernel/thread/sem.c:25-39`). `net_shutdown` stops activated
interfaces but retains the list (`kernel/net/net_core.c:220-274`). Repeating
`bba_init` after success would reset registration flags and append the same
static node twice. Current contract requires the existing `INIT_DEFAULT` boot;
any future boot-time Ethernet registration must reconcile ownership first.

Once registration succeeds, every negative `net_init` result refuses startup
with appended `NET_E_STARTUP` (existing error values unchanged; current generic
CONNECTION LOST text). Never fall back to modem or accept a saved IP after a
stack failure. KOS can fail workqueue allocation after device activation but
before setting `net_initted`; ordinary `net_shutdown` then does nothing.
Capture the static default device, call normal shutdown, stop/shutdown only
remaining flagged resources and clear the default. DHCP failure already has
`net_initted`: normal shutdown clears flags, so callbacks are not repeated.

Actual function extracted into KOS-stub lifecycle harness: strict, fast-math,
ASan+UBSan PASS. Covers missing-adapter retries, post-registration detection,
allocation and link-start failure, partial workqueue failure with saved IP,
DHCP refusal, no duplicate cleanup/modem fallback, successful open, 1,000
close/reopen cycles and static addressing.
Strict SH4 `-Wall -Wextra -Werror` compile PASS. Privacy checks PASS.
These prove source lifecycle behavior, not adapter/DHCP/runtime success.

## Budget risk carried to final PR

Exact pinned b8 object list relinked, replacing only `net_kos.o`:

| Cost | Bytes |
|---|---:|
| net_kos object text increase | 88 |
| net_kos object BSS increase | 1 |
| Full ELF text increase, including newly pulled BBA driver | 8,012 |
| Full ELF data increase | 4 |
| Full ELF BSS increase | 236 |
| Actual `_end` address increase, including alignment | 9,324 |
| VRAM / AICA increase | 0 / 0 |

Baseline relink section sizes match original b8; raw binary differs only in
65 KOS build-identification bytes. Private relink needs existing build-string
sanitization before any publication. This source correction has **no resident
offset**. User authorization to implement for feature completeness supersedes
the earlier no-offset integration hold; it does not establish measured memory
fit. Final PR must disclose the growth and remaining runtime qualification.
Full corrected image/link and loaded-map acceptance remain OPEN.

The prior 132 KiB bring-up estimate omitted the BBA RX worker. KOS
`broadband_adapter.c:428-466,910-927` and `kernel/thread/thread.c:413-414` give
85,120 B ring/table +32 KiB RX worker +32 KiB network workqueue +16 KiB bring-up
worker = **167,040 B**, before allocator/thread/socket/DHCP metadata. The old
132 KiB admission check cannot establish fit. Corrected preflight refuses below
192 KiB (known minimum plus29,568 B provisional metadata margin); this margin
is not a measured upper bound or gameplay-fit acceptance. No reserve reduction
authorized: verify loaded-map free memory >=2 MiB, UPFAIL0 and existing VRAM
reserve for runtime acceptance.

Remaining SDK failure risk: BBA `if_start` does not check
`thd_worker_create_ex` for NULL before polling/using its RX worker. The caller
cannot unwind a failure that asserts inside `net_init`, nor access the private
RX-worker pointer. The higher preflight reduces exposure but cannot guarantee
allocation under fragmentation/concurrent activity. No shared SDK edit made;
full low-memory/IRQ robustness remains an explicit upstream limitation. A
separate private NULL-guard experiment was not adopted; broader SDK redesign
was stopped by Lead. Qualify ordinary startup, heap use and reconnect next;
escalate the upstream limitation if reproduced or required by an acceptance gate.
