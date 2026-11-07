# Native tick scheduler prerequisite

Source-only, unlinked checkpoint. No game tick, physics, weapon/life work,
input generation, socket send or readiness is implemented by this module.
Campaign55 / MP15 unchanged; paired-play and live resource acceptance OPEN.

## Native contract

Pinned OpenCE899219cc:

- `source/game/game_time.c:176-185`: clock correction resets fractional time.
- `source/game/game_time.c:393-524`: distributed client runs30 ticks/second,
  capped30 per frame; over-cap frames discard leftover. A first-clock hold
  permits no simulation ticks; only fractional remainder survives each frame.
- `source/game/player_queues_new.c:709-715`: input belongs to the native tick
  before game_time increments it.
- `port/linux/game/network_distributed.c:2764-2797`: send only actual tick input.

`src/net/opence_tick.c` reuses existing `opence_clock` and accepted player
inbox. Frame planning computes a bounded count without changing game clock.
Begin reserves one exact identity/epoch/tick token; complete consumes it once
and increments clock exactly once. Repeated, stale, wrong-life and out-of-order
tokens cannot advance. Connection/content restarts, object/life/roster changes
and forward correction invalidate planned work and tokens. Epoch never wraps.

Forward correction stages its target behind a mandatory reset barrier. Caller
must first reset control, prediction, hit and interpolation histories, then
acknowledge the current epoch; only then may it synchronize its game clock.
Neither acknowledgment nor correction earns tick completion or input history.
No control-blocked parameter exists: an online pause menu releases controls,
but must not silently pause network simulation.

The helper cannot prove the caller executed a full game tick. Runtime wiring
must call complete only after actual physics AND weapon/life/game work succeeds.
A partial simulation failure requires scheduler close and complete world
teardown, not retry against a partially changed world. A physics-only callback
returning success is not a legitimate substitute.

Missing/dead/riding local life is explicitly blocked as unsupported lifecycle
in this on-foot prerequisite, not represented as native network pause semantics.
Implement native death/respawn timers, inventory/weapon selectors and full tick
ownership before connecting this to `level.c` or transmitting player input.

## Verification and cost

Strict/fast/address+undefined-sanitizer contract runs:21,233 checks each PASS.
Pinned actual frame-budget calculation extracted unchanged from game_time.c:
100,000 differential frames each strict/fast PASS, including held fractions,
zero-tick frames, normal cadence and over-cap stalls. This tests scheduler
contracts with synthetic accepted-life fixtures, not simulated gameplay.

State52 B, token28 B caller-owned. Standalone SH4-Os text1368 B, data/BSS0 B;
largest individual stack frame64 B (bind), not complete call-chain stack cost.
No current linked RAM/VRAM/AICA change:0 B each. Static target assertion proves
world+control+scheduler+256 B fits existing native navigation union. Future
actual layout/link/free-memory floor and full call-chain stack remain gates.
