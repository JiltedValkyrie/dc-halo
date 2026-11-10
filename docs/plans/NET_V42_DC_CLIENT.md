# Network v42 on the Dreamcast client

Branch `fix/modem-compact-v42`. Every native client moves to one compact protocol, version 42. The wire format is the server's
(`port/linux/game/dce_compact.{c,h}` in the OpenCE server tree, branch `dce-compact-v42`; `src/net/dce_compact.{c,h}` here is a byte copy
with a two line note, never edited here).

The three-byte unchanged-delta decoder correction (respawn rescue) is in that server source too: `269a3232`, contained in
`729a5af1` (branch `dce-compact-v42-playerless60`), the build the official servers run. See
[the rescue handover](../archive/multiplayer/MODEM_RESPAWN_RESCUE_20261108.md).

## What the client does

- **Version.** `OPENCE_SESSION_NETWORK_VERSION` is 42 (v32 stays for the older host profile). A host that advertises any other
  version is refused with its own transport error, `OPENCE_TRANSPORT_VERSION`, and the join screen says "HOST VERSION DIFFERS: update
  your disc, or ask the host to". DN (DC only) play is not touched.
- **Kind 96 (object changes, reliable).** A generation byte, then records. The stream state (`opence_compact_t`: last look per
  definition, last definition, last game state) is rebuilt at every new generation byte. Same checks as `opence_dist_object`.
  A record read whole but not a valid object is skipped; a cut record breaks the stream until the generation changes.
- **Kind 98 (game state, reliable).** Whole or a byte diff of the last state, rebuilt in `opence_compact_t.state` (1536 B) and read as
  the standard Slayer's 1412 B rules (kind 7). Any other size is left unapplied.
- **Kinds 99 and 100 (unit and object states, datagrams).** Delta chains: 16 unit chains by player index, one object chain per
  world slot. They survive a generation change and are cleared when the world begins and when an object slot is freed. Each record is
  rewritten as the legacy kind 2 or 6 entry and read by the existing code. A delta whose base is not held is dropped and the next input
  carries bit 0 of its pad byte (byte 3 of the input header); the host answers with keys, at most once in 0.5 s.
- **Kinds 97 and 101** (kills, relayed actions) are read by nothing in this client and ignored quietly.
- Legacy kinds 5 and 7 (and 2/6/15) still decode, for a v32 session or anything the host did not transcode.

## Cost (SH-4 sizes)

| What | Bytes |
| --- | --- |
| `opence_world_t`, before v42 | 5248 |
| + compact stream state and counters (`opence_compact_t` 2448 + 16) | 7712 |
| + datagram chains (16 unit chains 1152, 128 object chains 5120, flag and counters 20) | 14004 |

The world sits in the match union (non-POC builds, budget 5632 before v42) or on the heap under `mp_native_t`'s 96 KiB ceiling
(POC builds); the budget assert in `opence_world.h` is 14080.

## Diagnostics (`NET_MODEM_DIAG=1` images)

`DCECOMPACT objects=N / states=N / units=N / objectstates=N` rows each time a count doubles, and a `DCECOMPACT closed ...` summary with
the counts of records, drops and bad frames when the world closes.

## Tests

`tests/opence_compact_test.c` makes records with the server's encoder, frames them as the server does, and reads them through the
client decoders and the world (`tests/test_opence_compact.py`: strict, fast-math, sanitizers).
