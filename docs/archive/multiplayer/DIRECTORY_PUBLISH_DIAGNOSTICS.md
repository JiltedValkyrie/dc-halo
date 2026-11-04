# Directory publisher diagnostics - 2026-11-04

Source-only, SERIAL_VERBOSE guarded. No image, runtime, transport or gameplay acceptance.
No gameplay/wire-policy change; DCE publisher extension, not an OpenCE gameplay departure.

One worker summary per completed publish interval; early setup failure emits once.
Hard cap eight lines per publisher lifetime. No per-frame output. Later reason changes
remain silent after cap. Counters saturate at 255 and remain cumulative across intervals.

`DIRPUB phase=N error=N http=N ticket=N challenge_rx=N ack_sent=N ack_send_fail=N`

| Phase | Boundary |
|---|---|
| 1 | Endpoint configuration |
| 2 | Private identity load |
| 3 | Trusted clock / seed consume |
| 4 | Request signature |
| 5 | HTTPS exchange; status zero means no parsed status |
| 6 | Signed ticket parse / server-ID match |
| 7 | Ticket accepted; ownership-proof wait |

Error uses existing DB_ERR enum. HTTP status observational only: even rejected status
can appear; it does not relax expected-status or signature checks. Ticket flag means
valid signed ticket parsed, not public listing. Challenge count means mailbox admitted,
not proof verified. ACK sent means local net_link_send accepted 121 bytes, not remote
receipt. Send-failure count means attempted send returned another value. Dropped packets,
link-down suppression and lost remote packets are not classified by these counters.
No private keys, signatures, nonces, tickets, endpoint values, raw packets or bodies logged.

## Cost and gates

SERIAL_VERBOSE=0: publisher and fetch optimized host objects byte-identical to parent
1ef20e83; original type layouts remain. No added data/BSS, heap, VRAM or AICA.
SERIAL_VERBOSE=1, measured x86_64 host compiler: publisher job 23024 -> 23032 B (+8 B
job heap), HTTP reply 340 -> 344 B (+4 B stack object). Combined text/rodata +418 B;
data 0 B, BSS unchanged. VRAM/AICA delta 0 B. No memory offset claimed. SH-4 target
sizes/stack-frame deltas and emitted-serial runtime cost remain unmeasured; Lead budget
approval required before a target image. No SDK/image build performed.

## Verification

- Actual publisher state machine with fixture transport: eight scenarios, strict and
  ASAN/UBSAN: success, endpoint/identity/seed failures, HTTP 400, rejected signed ticket,
  failed local ACK send, long session capped at eight lines.
- Exact numeric-only output shape; proof/send observations and quiet-OFF object equality.
- Existing publisher strict + ASAN/UBSAN lifetime/retry/delete/drain fixture PASS.
- Existing actual C HTTP/seed fault harness: 280 checks PASS.
- Request lifecycle and local-path guard PASS.
- Fetch OFF object identity and ON strict compile PASS.

Tracker handoff: existing multiplayer directory qualification row remains CODED/OPEN;
add bounded publish diagnostics as source-qualified only. Campaign 55%, MP 15% unchanged.
