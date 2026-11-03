# DC baseline multiplayer and OpenCE crossplay spike

Owner: contributor lead. Started 2026-11-03. Branch: `feature/pvp-modern`.
User authorized this branch, this plan commit, pushing the branch to origin,
and iterative spikes. This is not approval to merge main or publish an image.

## Starting point

Start from `origin/feature/networking` at `50b155978318fd1073e45d36b32d292f38ecff50`.
It supplies the DC UDP protocol, KOS BBA/modem backend, and session driver.
The host/join menu and match loop do not call that driver yet. Offline bots
and a compiled networking layer do not establish two-human gameplay.

After committing and pushing this plan, integrate the six newer multiplayer
commits through `origin/feature/multiplayer` at
`729a759220dcc9a82fd04ed5087a4722826d0ec8` before gameplay wiring. Recheck tips,
review the merge, and retain both parent histories. Do not merge campaign/main
changes opportunistically. Work in an isolated checkout; preserve other lanes.

## Two modes

| Mode | Initial peers | Compatibility contract | Acceptance |
|---|---|---|---|
| DC baseline | Two instances of Halo DCE, first Flycast/BBA, then physical Dreamcast | Preserve `src/net_proto.h` v1 control packets, build check, 200-byte payload ceiling and existing link lifecycle; no OpenCE bytes on this connection | Join, matching map/rules, spawn, move, fire, damage, score, death/respawn, end, rematch, leave/rejoin |
| OpenCE crossplay (experimental) | One DCE client and one native OpenCE PC host | Separate adapter and explicit opt-in. Pin an OpenCE revision and network version; reject unsupported versions/maps/rules before loading | First a real OpenCE handshake, then a shared-map movement test, then a complete two-player Slayer round |

DC mode is the supported baseline goal; crossplay must never silently replace
its protocol or make it depend on a PC service. Preserve offline bot matches.
Initially support two humans, one small CE map and Slayer, without bots or
vehicles in the network match. Broader player counts and modes need new gates.
Do not call the existing transport or the first spike a playable baseline.

For DC peers, retain explicit build/map/rules checks and documented failures.
Existing v1 build equality is stricter than future wire compatibility; do not
remove it just to make differing builds join. Future extensions need versioned
capability negotiation and deliberate old-peer refusal, not an implicit fallback.

## OpenCE reference and feasibility boundary

Pin the locally inspected OpenCE revision
`899219cc0a14b03bc12f0517a1e9ee4c37158af8` (network version 41 in
`port/linux/include/halo_port_limits.h`). Revalidate at any revision change.
OpenCE on Windows, Linux, Android and web has its own crossplay. SteamOS can use
its portable Linux build; native macOS is listed as work in progress.
This does not establish interoperability with DCE, retail Halo PC/Custom
Edition, MCC, Xbox system link, or Xbox Live. Those are not initial targets.
Custom Edition map support is not retail-client protocol support.

Reference paths relative to the OpenCE root:

- `port/linux/NETCODE.md`: host-authoritative distributed simulation, prediction,
  version checks, join and replication. Retail lockstep is not the PC port model.
- `source/networking/network_game_protocol.h`: ports and rejection reasons.
- `source/networking/network_connection.c`: reliable/unreliable endpoints.
- `source/networking/network_client_manager.c`: join acceptance and start path.
- `source/networking/network_messages.c`: message formats/serialization.
- `port/linux/game/network_distributed.c`: authoritative state updates.

DCE v1 is a different wire protocol, despite sharing port numbers. A gateway
alone cannot reconcile different collision, movement, weapon rules, object/tag
identities, map checksums, tick timing or state ownership. Prefer a bounded
OpenCE-side adapter if a direct DCE implementation exceeds its memory/CPU budget;
that would require a modified OpenCE host and must be labelled as such.
Do not add a second full simulation or WebRTC stack to the Dreamcast as a shortcut.

## Ordered iterations

| Step | Deliverable | Pass condition | What it does not prove |
|---|---|---|---|
| S0 | This plan committed and pushed | Remote branch SHA equals local commit | Any runtime functionality |
| S1 | Windows/Linux host harness using the actual DCE C session code over loopback UDP | Handshake, payload exchange, wrong-build refusal, leave/rejoin and existing fault tests pass; baseline header unchanged | Flycast, KOS, modem or gameplay |
| S2 | OpenCE compatibility probe and source-pinned protocol contract | Establish the real discovery/join boundary, version refusal, and the smallest adapter requirement; retain reproducible commands/results | Crossplay until an actual OpenCE peer participates |
| S3 | Two isolated Flycast instances using BBA | Paired logs identify both builds; correct network setup and bidirectional traffic | Console or WAN acceptance |
| S4 | DCE baseline 1v1 Slayer | Full match lifecycle above, packet faults, no game-thread blocking, no offline regression | OpenCE crossplay |
| S5 | OpenCE shared-map spike | Actual OpenCE host plus DCE client: join, two positions, movement, shot/damage and respawn agree | All maps, modes, Internet service or retail Halo compatibility |

Stop expanding crossplay after a failed feasibility gate; record the exact
missing layer and keep DC baseline progress independent. A synthetic PC endpoint
or replay fixture must be labelled synthetic, never an OpenCE interoperability pass.

## Verification and budgets

- Host-only tools/tests add **0 B to Dreamcast RAM, VRAM and AICA**, because they
  are outside the game build. Any later linked code must report measured text,
  data, BSS, peak heap, per-tick CPU and bandwidth before admission.
- Preserve end-load heap >= 2 MiB, free VRAM >= 448 KiB and UPFAIL=0. Existing
  networking estimates are not fresh hardware measurements.
- Test loss, reordering, duplication, truncation, invalid endpoints, version/build
  mismatch, disconnect, timeout, clock/sequence wrap and reconnect. Keep bounded
  receive work, queues, payload sizes and retry duration; no per-frame logging.
- BBA first. Retain modem code and its lower rate budgets; no modem acceptance
  without a physical Dreamcast/DreamPi test. Do not raise its packet ceiling.
- Two Flycasts need isolated configs/save data. Disable DCNet/UPnP for the local
  spike, verify routing/NAT rather than assuming emulator netplay supplies it.
- Targeted protocol tests first. The full suite, when required, uses ten shards.
  Source, host tests, SH-4 build, Flycast, hardware and WAN evidence stay separate.
- No asset conversion, visible-look changes, SD writes, release images, public
  servers, automatic schedules or main merge are part of this first spike.

## Checkpoint and handback

After each bounded iteration: update the corresponding `FEATURE_GAPS.md` row
and this result table, run relevant checks, inspect the exact diff, commit owned
files only, push `origin feature/pvp-modern` without force, and verify the remote
SHA. Never push private assets, paths, configuration, credentials or raw dumps.
Campaign version stays unchanged: networking probes add no campaign progress.

| Date | Step | Evidence | Status / next action |
|---|---|---|---|
| 2026-11-03 | S0 | Plan commit `9bf5e203` pushed and remote SHA verified | COMPLETE; no runtime claim |
| 2026-11-03 | Integration | Multiplayer tip `729a7592` merged without conflicts in `b685e3cd` | Source merge only; combined game build/boot not tested |
| 2026-11-03 | S1 checkpoint | `tools/net/pvp_probe.py`, C bridge and `tests/test_pvp_probe.py` prepared | VALIDATION PENDING; no transport pass claimed yet |

### Resume at the latest checkpoint

Fetch and check out `origin/feature/pvp-modern`; do not resume from main or
feature/networking. The active contributor checkout is native Windows. Another
WSL build has priority: **do not start Halo WSL jobs, asset conversion, image
builds or two Flycasts while it is active**. No recurring automation is authorized.
Use one CPU core and below-normal priority for the small Windows host checks.

S1 uses two OS processes, the unchanged `src/net_proto.h`, loopback UDP sockets,
and a synthetic marker payload. The C bridge is a host-only shared library.
Build hashes and fixture CRCs are synthetic; no player simulation is present.
New tests cover data/leave/rejoin, build rejection, map rejection, foreign and
oversized packets, and a bounded silent-peer deadline. Existing `tests.test_net`
supplies deterministic loss/reorder/duplicate/clock/sequence cases.

Compiler: any working host GCC, or this repo's `tools/cc_shim` with Zig.
Set `CC` to the compiler executable, then run serially:

```text
python -m unittest tests.test_net tests.test_pvp_probe tests.test_mp_makefile tests.test_no_local_paths
python tools/net/pvp_probe.py build --cc <host-compiler> --output <owned-scratch>
python tools/net/pvp_probe.py host --library <built-library> --sessions 2
python tools/net/pvp_probe.py guest --library <built-library> --peer-port <ready-port>
```

Run the guest twice to complete the two-session host probe. Endpoint tools bind
loopback only and stop at a deadline; do not use them as a game server. First
finish these checks and record results, then proceed to S2's real OpenCE wire
contract/discovery probe. No OpenCE peer has participated. Campaign version
unchanged; new tooling adds 0 B to Dreamcast RAM, VRAM and AICA. The merged
upstream multiplayer changes have not been newly budgeted or booted here.

Sources: [OpenCE README](https://github.com/OpenCommunityEdition/OpenCE),
[OpenCE netcode](https://github.com/OpenCommunityEdition/OpenCE/blob/main/port/linux/NETCODE.md),
[Flycast](https://github.com/flyinghead/flycast). Existing local detail:
[NET_PROTOCOL.md](NET_PROTOCOL.md), [NETPLAY_SPIKE.md](NETPLAY_SPIKE.md),
[OPENCE_REPLICATION_MODEL.md](OPENCE_REPLICATION_MODEL.md).
