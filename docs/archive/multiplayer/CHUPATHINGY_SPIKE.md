# Optional Chupathingy crossplay spike

Status: OPEN, 2026-11-06. Isolated branch `feature/chupathingy-crossplay-spike`,
from Build 14 `3855458d1c9afa33487b23b2b91b3dfea01f379d`. User authorized a
spike and GitHub writes, not a merge, deployment or release image.

## Direction

Keep the native Dreamcast engine and the current DCE v7 multiplayer. Reuse the
existing experimental OpenCE adapter for Chupathingy's shared game protocol.
Do not replace DCE with Halo 64 Link or require a PC simulation companion by
default. The Vita port is the closer architectural reference: it selects the
wire/rules per game and preserves its own multiplayer behavior separately.

Build 14 already has the DCE network match, eight total player slots, up to four
human consoles, bots, modes, vehicles and reconnect work. None is being rebuilt
or reduced here. The older two-player native adapter is a SEPARATE integration
boundary, not a statement about DCE multiplayer progress.

## First committed experiment

`tools/net/chupathingy_probe.py` wraps the existing
`tools/net/opence_discovery.py`; it does not duplicate its codec or transport.
It is a HOST-ONLY developer probe, not a wired game feature:

```sh
python -m tools.net.chupathingy_probe
python -m tools.net.chupathingy_probe --crossplay --host 127.0.0.3 --port 5150
python -m unittest discover -s tests -p 'test_chupathingy_probe.py' -v
```

Without `--crossplay` no query is attempted, even with an invalid endpoint.
With it, the existing probe queries one IPv4 loopback endpoint, sends at most
three searches, and keeps its deadline and receive budget. Start the intended
Chupathingy host separately with legally supplied maps. This command does not
start a server, fetch assets, contact public matches, or change configurations.

The report distinguishes an incompatible advertisement from a discovery
candidate for the current native adapter. The initial profile is network 41,
stock Slayer, Xbox Blood Gulch, no join-in-progress, at most two ADVERTISED
player slots. A host with two occupants but capacity 128 still exceeds this
native adapter. No older version is relabeled as 41. Neither a version match
nor a map name proves map identity, peer identity, admission or gameplay.

Every result keeps `join_attempted` and `gameplay_accepted` false. There is no
TCP join, fake precache/loaded acknowledgement, Delta account or tunnel setup.
A plain OpenCE-compatible advertisement cannot establish that the process is
Chupathingy; peer identity remains explicitly unverified.

## Runtime integration contract (NOT IMPLEMENTED by this commit)

| Gate | Required behavior |
|---|---|
| Build | Proposed `MP_CHUPATHINGY=0` by default; enabling requires the existing native adapter build. Do not silently enable it in release recipes. |
| CROSSPLAY OFF | Existing DCE v7 path, directory, relay, player limits and modem behavior unchanged. No Chupathingy query or allocation. |
| CROSSPLAY ON | Explicitly select the audited native contract for the chosen host; latch it for that connection/match. No live protocol switching or silent fallback. |
| Unsupported host | Explain the actual version, capacity, map or rules limitation before loading. No version spoofing or bypass of real content checks. |
| Authority | Retain host-owned health, damage, deaths, inventory and scores. Reuse the DCE rendering/movement bridge rather than a second complete engine. |
| First game | One DCE client and one PC peer, verified Xbox Blood Gulch, stock Slayer, constrained host. Other DCE modes/maps stay available in DCE mode. |
| Internet | Separate gate after direct local interop. The DCE relay does not itself implement Chupathingy's tunnel or Delta. |

## Reuse and work order

1. Run the probe against a pinned REAL Chupathingy binary. Record its actual
   advertised version and layout; do not infer them from its release name.
2. Exercise the existing `opence_session`, `opence_transport` and content
   admission against that host, without fabricated load completion. The pinned
   v41 contract uses the expanded join request and a 13,136-byte settings record.
3. Compare the preserved `native-client-gameplay` checkpoint to Build 14 before
   applying anything. Reuse `opence_world`, native object/tag bindings,
   prediction, authority, weapons and report work; do not blindly cherry-pick
   the older level/menu code over current DCE integration.
4. Add the build/runtime gate and OFF-path regression coverage before wiring
   an experimental in-game join. Audit map provenance, salted IDs, clocks,
   slot translation and all settings, not just advertisement compatibility.
5. Prove real movement, shooting, damage, inventory, death/respawn, scoring,
   match end and reconnect with Chupathingy. Then qualify BBA hardware and
   modem/DreamPi separately. A passing discovery probe earns no gameplay credit.

## References inspected

- Vita `cbcdbe8c76430cfb61eb4fbf0e465f01d7503d28`:
  [per-game wire contract](https://github.com/BirchWoodGod/halo-ce-vita/blob/cbcdbe8c76430cfb61eb4fbf0e465f01d7503d28/port/linux/include/network_wire.h)
  and [v40/v41 protocol specification](https://github.com/BirchWoodGod/halo-ce-vita/blob/cbcdbe8c76430cfb61eb4fbf0e465f01d7503d28/docs/opence-net41-spec.md).
  Its supported-version list is backed by version-specific code. Do not copy
  that list into DCE without implementing and verifying each contract.
- Chupathingy `a693af691945cf3941dd8e7a7c2242e783e8fdbd`:
  [Delta protocol boundary](https://github.com/ChupathingyCE/chupathingyce/blob/a693af691945cf3941dd8e7a7c2242e783e8fdbd/port/linux/include/delta.h).
  Delta extras are separate from the shared game protocol. At newer legacy
  versions, flag 0x04 can mean dedicated server; it is NOT proof of Delta.
- DCE source contract remains OpenCE `899219cc`; existing probe and native
  source citations remain authoritative until deliberately re-audited.

No Vita or Chupathingy implementation code is imported. Their source licenses
must be reviewed separately before any later code reuse.

## Evidence and remaining gates

20 focused Python tests passed, including opt-in OFF/no-query behavior,
version/capacity/map/rules rejection, a real LOCAL UDP exchange with a SYNTHETIC
advertisement peer, nonce rejection and token-redacted output. The existing
`opence_discovery.py` used for these tests matched its Git blob
`e4825bf915027b7d14ab7a60236b5b079d612855` exactly.

No real Chupathingy process, retail assets, SH-4 build, Flycast match, physical
console or full regression suite was run. Independent project review remains
open. Dreamcast runtime RAM/VRAM/AICA/text cost: 0 B added by this host-tool
commit; there are no game-source or build-recipe edits. No version/build credit.

The central tracker and multiplayer index are unchanged in this initial
research branch. Before runtime integration or merge, add the following row to
`docs/plans/FEATURE_GAPS.md` and link this note from the multiplayer index:

| ID | Gap | State |
|---|---|---|
| F-PVP-CHUPATHINGY | Optional Chupathingy interoperability through the native CROSSPLAY adapter | OPEN: opt-in host discovery/profile probe tested; real-host admission, runtime gate, gameplay and target budgets unqualified. No changes to DCE v7. |
