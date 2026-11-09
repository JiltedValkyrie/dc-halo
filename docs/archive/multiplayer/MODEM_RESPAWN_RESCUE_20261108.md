# Compact-v42 modem respawn repair candidate

Audit: 8 November 2026. Published for review: 9 November 2026 UTC.

Branch: `feature/modem-respawn-rescue-20261108` in `lamb2k/dc-halo`.
Base: `73b17a5f63f5714f7ce89e4f2eba55f9f0c795fe` (`fix/modem-compact-v42`).

Status: **CODED (need boot)**. Four source fixes and deterministic host regressions
are included. No disc was built, no server was deployed, and no Flycast or console
acceptance is claimed. The exact cause of the reported g1z1 run remains unassigned
without its complete logs and matching server source.

## Changes

| Fix | Failure mechanism | Repair |
| --- | --- | --- |
| Retain network-owned corpse slots | Native tick advances corpse age after the frame-start clamp. The next frame polls the network before that clamp, allowing the actor allocator to reuse an old body's slot. A later old-ID deletion can clear the new body. | Clamp retained corpses immediately before `populate_actors` in `mp_native_spawn_biped`. Existing explicit capacity retirement still marks bindings dropped before reuse. |
| Reject placeholder authority handles | A dropped placeholder or retired corpse can name a numeric slot occupied by a different live body. | `mp_native_resolve` refuses every nonzero `dropped` state. |
| Retry failed living-player construction | A failed create reserves a dropped binding. Replaying the same full ID used to skip the constructor forever. | Reserve dropped value 2 for failed living bipeds owned by an admitted player. Retry only on validated reliable create replay, retaining the reserved generation and creation tick. Value 1 remains terminal for unsupported/dead/retired bodies. |
| Accept unchanged compact deltas | The encoder emits head/base/zero-mask as three bytes; the decoder rejected buffers shorter than four, then lost the next delta's base. | Permit three-byte deltas while keeping an explicit four-byte minimum for keys. No wire-format change. |

Keep the authority guard and failed-create recovery together. Neither creates a
body from unit updates, grants local spawn authority, adds a retry timer, nor
adds a transport request. Repeated unit states cannot invoke the constructor.
Constructor failures still need their actual runtime reason investigated.

The corpse pin scans at most the existing 128 world bindings on biped creation.
It skips dropped bindings, maps the local-player sentinel through `pose_actor`,
and changes only an occupied dead actor whose age exceeds its death duration.
It adds no per-frame scan or new pool. The shared campaign allocator is unchanged.

## Source and parity trace

Client paths: `src/level.c` (`mp_level_poll`, `mp_native_spawn_biped`,
`mp_native_destroy`, `mp_native_resolve`); `src/net/opence_level_tick.inc`
(`mp_native_frame`); `src/gameplay.c` (`gameplay_spawn`,
`gameplay_actor_death_done`, `gameplay_update_native_tick`); and
`src/net/opence_world.c` (`change`, `destroy`, `opence_world_resolve`).

OpenCE reference is the published server at
[`d41c34f6`](https://github.com/lamb2k/opence-dce-server/commit/d41c34f61a2e96258670ee57e3b8503fb2e6a4e4):

- [`port/linux/game/network_objects.c`](https://github.com/lamb2k/opence-dce-server/blob/d41c34f61a2e96258670ee57e3b8503fb2e6a4e4/port/linux/game/network_objects.c): `distributed_client_create` installs ownership only after actual creation returns the exact salted ID; `distributed_client_create_failed` requests bounded replay after refusal; `network_objects_handle_changes` matches the full ID for deletion; `distributed_client_delete` detaches that object's references before deletion.
- [`port/linux/game/network_distributed.c`](https://github.com/lamb2k/opence-dce-server/blob/d41c34f61a2e96258670ee57e3b8503fb2e6a4e4/port/linux/game/network_distributed.c): `distributed_handle_unit_state` requires a known verified nondead body before attaching the player on host authority.

The allocation-boundary corpse pin is a Dreamcast actor-pool adaptation that
preserves host-owned lifetimes. Host create/delete and full-ID binding remain
authoritative. This reference server is version 41, not the missing v42 test host.

## Integration note at publication

The active `fix/modem-compact-v42` branch advanced to
[`2ceacc16`](https://github.com/lamb2k/dc-halo/commit/2ceacc163e08161f43a955881ecb14a92826a2b5)
after this candidate was prepared. Its three new commits change only
`src/level.c`: `4bd930d2` retires an old world binding when a new biped reuses its
actor slot; `6ae6462e` and `2ceacc16` add and correct lifecycle diagnostics.

That retirement approach addresses the same delayed-delete ownership failure as
this candidate's allocation-boundary corpse pin, with a different lifetime
policy. This review branch retains its original tested base. Integration must
reconcile those policies and preserve the newer diagnostics; do not replace the
active branch's `src/level.c` wholesale. The combined strategies have not been
tested. The authority guard, failed-create recovery, compact decoder correction
and new regressions were absent from that active head when checked.

## Matching server (resolved)

Update 2026-11-09: the server fork has the decoder change as `269a3232` ("dce_unit_decode accepts the 3-byte unchanged delta (head, base,
mask); keys still need 4"), contained in `729a5af1` (branch `dce-compact-v42-playerless60` of `lamb2k/opence-dce-server`), whose build
is the live binary on the official servers. The server's `port/linux/game/dce_compact.c` and `src/net/dce_compact.c` here are identical
apart from header comments. The review patch that stood next to this note is removed. The history below is kept as it was written.

The canonical codec named by the client is
`port/linux/game/dce_compact.{c,h}` on server branch `dce-compact-v42`, reference
`9e974740`. That WIP branch was not available on the fork when checked. The
published `dce-modem-xp` branch at `d41c34f6` advertises version 41, while this
client requires 42. Changing the version number alone cannot reconcile them.

This isolated review branch includes a client decoder correction pending
canonical synchronization. The adjacent
review patch (since removed) targeted the
documented server path, but its context was derived from the vendored client
copy. It has **not** been applied or tested against the unavailable server WIP.

The local agent must preserve and push its actual server WIP, inspect/apply the
decoder change there, then synchronize the canonical codec into this client.
Record client SHA, server SHA, disc hash and test settings together. Do not
substitute the older published server or overwrite the active modem branch.

## Validation

| Check | Baseline | Candidate |
| --- | --- | --- |
| Unchanged compact delta | 5 failures / 14 checks | 14 / 14 pass |
| Failed-create recovery | 17 failures / 142 checks | 142 / 142 pass, strict, fast-math and ASan/UBSan |
| Existing compact integration | 312 / 312 pass | 312 / 312 pass with codec and recovery combined |
| Existing world fixture | Existing baseline behavior | 192 / 192 assertions pass with the combined candidate |
| Actual-function corpse/authority fixture | Old delete destroys replacement; dropped handles resolve | Replacement survives; dropped handles rejected; explicit retired-slot reuse and local pose proxy checked |

Repository-native commands, from a complete checkout with the normal host C
compiler and SH4ZAM dependency:

```sh
python -m unittest discover -s tests -p 'test_dce_compact_unchanged.py' -v
python -m unittest discover -s tests -p 'test_opence_world_create_retry.py' -v
python -m unittest discover -s tests -p 'test_opence_native_lifecycle.py' -v
python -m unittest discover -s tests -p 'test_opence_compact.py' -v
python -m unittest discover -s tests -p 'test_opence_world.py' -v
python -m unittest discover -s tests -p 'test_no_local_paths.py' -v
```

The lifecycle regression derives the real constructor, `populate_actors`, actor
allocator, native tick, resolver and destructor from current production source.
All six cases pass; the baseline fails four ownership/resolver cases while both
reclaim controls pass. Accepted transport receipts are represented by bindings
after successful construction. Peripheral assets, AI, vehicles, projectiles and
cosmetic services are mocked. No rendering or live transport is executed; this
proves the lifetime invariants, not a complete rendered respawn.

The cloud source checks used a host-only reciprocal-square-root shim for the
absent SH4ZAM checkout. That shim is not a game change. Leak scanning was disabled
in this traced host environment; AddressSanitizer and UndefinedBehaviorSanitizer
remained enabled. No SH-4 size, timing or linked-image evidence is substituted by
these host results.

Memory review: added persistent state/heap **0 B**, VRAM **0 B**, audio memory
**0 B**. Existing world/object layouts are retained. Added executable text and
target stack/CPU cost remain unmeasured. Required runtime reserves remain
2 MiB heap, 448 KiB VRAM and zero upload failures. Campaign 0.55 and MP 0.30
receive no progress credit; no version or build number changes.

## Remaining runtime gates

1. Reconcile the canonical server codec and pin the actual client/server pair (done: server `729a5af1`, see above).
2. Complete SH-4 compile/link, default-off identity and required pre-image tests.
   These changes require no asset rebake. The existing a10 golden/isolation
   source gates pass (9 checks); 4 private-asset checks were explicitly skipped.
   Default-off linked-binary identity still requires target tooling.
3. Force an early death with two clients before modem shaping. Correlate the full
   salted body ID, local slot, generation, creation result, player binding and
   local promotion. Exercise at least five deaths per participant and pressure
   the actor pool, including old delete arriving after new create.
4. Verify each replacement moves and fires; then repeat with delayed/lost states
   and modem shaping before physical DreamPi qualification.
5. Separately implement and validate normal native postgame presentation. Source
   inspection shows the native loop bypasses ordinary `mp_end_frame`/`end_ticks`
   advancement and host finish sets `mp_leave` immediately. Preserve final host
   scores, show the Carnage Report, allow explicit exit, then prove the next match.
   No results-flow patch is included here; a transient scoreboard is insufficient.

`dg_unit_drops` and `dg_object_drops` count unavailable compact delta bases, not
physical packet loss. Zero object drops does not prove successful construction
or player attachment. Soft mask bits 2/5/10/11 identify decode, create, inbox and
unit-callback failures respectively. The existing diagnostic cap can be exhausted
before death; retain bounded per-life evidence for the first failed transition.

If immediate playable modem scope is necessary, qualify the existing Crossplay
OFF / DCE v7 / two-human on-foot Slayer path independently. It does not join a
compact-v42 OpenCE server and still needs its own respawn, report and rematch proof.

## Integration result (branch `fix/modem-compact-v42-rescue`)

Base `2ceacc16` (4bd930d2 plus diagnostics) with 60063deb cherry-picked as `9fb69bc2`. The cherry-pick applied without conflicts.

Lifecycle chosen: the host owns every body's lifetime, so the **pin** (`mp_native_pin_owned_corpses`) is the first policy: a network-owned corpse keeps
its actor slot until the host deletes it, and a new body takes another slot. The **drop** of 4bd930d2 (an old object whose slot the new body takes is
marked dropped) stays as the backstop for the paths that still reuse a slot on purpose (a full actor pool, the reused-row path). It never fires when the
pin worked, because a pinned slot is occupied and is not chosen. Together with the `dropped` guard in `mp_native_resolve`, a late delete of an old object
cannot free a new body. The lifecycle regression (`tests/test_opence_native_lifecycle.py`) covers both, including the full-pool case.

Server: `dce-compact-v42-r2` carries the 3-byte unchanged-delta decoder fix (`269a3232`) and a repaired `HALO_DCE_TEST_KILL`. The hook did nothing before: a dedicated
host does not deal damage credited to a remote machine's player (`network_damage_deals` waits for that machine's report), and the hook credited the first
player. It now credits the other player and deals the kill as that machine's report (a normal respawn time instead of a suicide penalty).

Evidence (serial logs, captures) is kept in the fork lane's evidence folder, outside the repository. The Carnage Report gap noted above was confirmed on the match-end run: the DC shows
"Next game in 8 s", then leaves to the menu with no results screen.
