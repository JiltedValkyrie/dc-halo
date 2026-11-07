# Native crossplay: first Flycast / Dreamcast test

Status 2026-11-06: integrated experimental source, not a hardware-qualified release.
Branch `feature/chupathingy-crossplay-spike`. Runtime integration `d1fed8bc`.
The original Build 14 and `main` are untouched. No new image/version credit.

## What changed

`MP_CHUPATHINGY=1` compiles the recovered native gameplay path: real completed
simulation ticks, local prediction, native object bindings, weapon state,
host authority, damage reports and teardown. It requires `MP_OPENCE=1` and
`MP_OPENCE_WORLD_PROBE=1`. The normal build defaults OFF. The runtime CROSSPLAY
choice is still required; an ordinary DCE match does not allocate the native
match state. The ten guarded shared files reproduce their pre-integration
source when the POC build flag is OFF; this is a source-level isolation check,
not a byte-identical SH-4 executable measurement.

Native match state has a 96 KiB compile-time ceiling, not a claim that it uses
96 KiB. Actual SH-4 text, state size, socket lifetime and frame cost still need
measurement. Before native LOADED the path requires at least 2 MiB free main
RAM and 448 KiB free VRAM. These load checks do not establish sustained fit.

## Test scope

| Item | First test |
|---|---|
| Peer | One PC player-host and one DCE client; native gameplay network 41 |
| Content | The same original Xbox stock map on both sides; DCE's verified conversion |
| Match | Slayer, two advertised slots; see "Stock maps and map weapons" for the accepted rules |
| Link | Direct LAN native TCP and UDP, selected host port (normally 5150); BBA / Flycast BBA first |
| Excluded | Join-in-progress, host migration, native dedicated servers, custom maps, other modes, internet invites/tunnels, modem qualification |

The complete settings record must satisfy `opence_content.c:rules_match`, not
just the map name and Slayer label. Keep the remaining settings at the audited
profile defaults. A refusal is a useful test result; do not bypass it or pretend
the loader completed. A dedicated host plus two clients adds a third machine;
that is outside this initial native profile even if it has only two players.

The host-side admission tool understands 32 and 41. The playable runtime remains
41-only. A successful 32 lobby probe is NOT permission to run 32 gameplay.

## Stock maps and map weapons (Build 15 content lane)

Native join covers the 13 stock match maps in `tools/assets/mp_maps.py`, chosen by the host's settings. The lobby links first,
reads the map's tag path from the settings, then runs the content check for that map. A map outside the table (custom pack, other
game version) starts no disc read and shows UNSUPPORTED MATCH: DCE has no bake of it and no way to make one on the console.

| Host rules | Accepted when |
|---|---|
| Default Slayer, vehicles on | The map places no vehicle (11 maps). Blood Gulch and Sidewinder wait for vehicle support |
| Slayer, vehicles none, map weapons on | Any stock map except Carousel |
| Slayer, vehicles none, AR/pistol, no map weapons | Any stock map |

Carousel has a Slayer flamethrower row and the Dreamcast has no flamethrower weapon record, so map weapons on it are refused.
Rat Race's field generators have a 100 point shield the Dreamcast does not track: the host owns them and the shield stays drawn.
Weapon sets, teams and other modes stay refused by the exact rules check.

Stage every map at once; each needs its original map file and its bake's `weapons.json`:

```sh
python -m tools.net.chupathingy_testkit prepare --stage "<existing-staged-disc>" --out "<new-private-poc-stage>" \
  --maps all --source-maps "<folder of original .map files>" \
  --bake "<assets_build>" --image "out/$IMAGE"
```

Each map adds its OCCT sidecar (about 21 KB), a 48 B OCID and a rebuilt DPM1 on the private stage. No original map goes on the disc.
`python -m tools.net.opence_map_audit` lists what each map asks of the client.

## 1. Prepare a fresh private stage

Use the existing configured KOS build environment and the normal asset bake /
staging instructions in `docs/MULTIPLAYER_BUILD.md`. The following command copies
a previously staged disc into a NEW private directory, regenerates native salted
tag mappings and source identity with the existing exporter, and builds DPM1.
It never copies the original Xbox map onto the Dreamcast disc or downloads assets.
Parent directories must exist. Outputs are exclusive; a failed attempt is kept
for diagnosis and should be retried with a new destination, not overwritten.

```sh
IMAGE="$(python tools/build_number.py name --content multiplayer)"
python -m tools.net.chupathingy_testkit prepare \
  --stage "<existing-staged-disc>" \
  --out "<new-private-poc-stage>" \
  --source-map "<original-xbox-maps>/bloodgulch.map" \
  --weapons-json "<bloodgulch-bake>/weapons.json" \
  --image "out/$IMAGE"
```

Use the actual weapons export JSON associated with this bake. No runtime content
hash bypass is added. `CROSSPLAY_TEST.json` in the new stage records provenance
and explicit build arguments; keep the stage and this report private.

## 2. Build and inspect the executable, then the test image

From the project's configured KOS shell (on Windows, the documented MSYS2 shell,
not Git Bash), using a clean committed tree:

```sh
make mp-elf MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1
python -m tools.net.chupathingy_testkit check-elf out/halo-dce-mp.elf
```

The checker requires ELF32 little-endian SH and defined native runtime symbols.
It reports an ELF SHA-256, not a boot or gameplay pass. Run the project's full
10-shard pre-image checks on the configured local environment before packaging.
Then use the NEW stage and the numbered PARITYTEST filename above:

```sh
make mp-disc MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1 \
  MP_DISC_ASSETS="<new-private-poc-stage>" MP_CDI_OUT="out/$IMAGE" \
  MP_SERIAL_VERBOSE=1 MP_PADDING=0
```

Log the image source SHA, image SHA-256 and build row locally. Do not publish the
asset-containing image or copy it over an existing image. No image is produced
by CI; the SDK and legally supplied local assets are prerequisites.

## 3. Check the PC peer before booting DCE

Use a pinned Chupathingy build that genuinely hosts the shared v41 protocol, or
an audited OpenCE v41 host. On Chupathingy, `network.announce` /
`HALO_NET_ANNOUNCE=41` pins a supported hosting version; the implementation rejects
pins beyond its proven hosting range. Confirm the ACTUAL advertisement. Do not
relabel a 32 host or invent an unsigned version table to make this check pass.

On a development PC, using the existing host library builder and admission tool:

```sh
python tools/net/build_chupathingy_poc.py
python -m tools.net.chupathingy_admission --crossplay --lan \
  --host <private-host-ip> --port 5150 --name DCEPOC
```

This is only an admission probe. It leaves the lobby, sends no precache/loaded
acknowledgement, and supplies no gameplay proof. Check `network_version` is 41.
Do not run the probe alongside the console in a two-slot lobby.

Start a player-hosted match on the supported profile. Both native TCP and UDP
must reach that host; the DCE UDP relay is a different protocol. Keep LAN access
local. This procedure does not alter firewalls, routers, public listings or
server accounts. Flycast on the same PC must use a reachable host-side LAN
address, not the Dreamcast guest's 127.0.0.1. Confirm BBA connectivity first.

## 4. Boot and capture the result

In the POC image select MULTIPLAYER, enable PC CROSSPLAY, and JOIN. The POC
opens the explicit address page rather than querying the DCE directory. Enter
the controlled host's address/port. Native hosting from the Dreamcast remains
unavailable. CROSSPLAY OFF returns to DCE's existing network path.

Capture both clients' logs and the image/source hashes. Test in this order:

| Check | Required observation |
|---|---|
| Admission and load | Same map/roster, actual local load, real object synchronization; no fabricated ready state |
| Movement | Both sides move, turn, jump and crouch; corrections do not persistently fight the controls |
| Combat | AR and pistol, reload/swap, shots and damage in both directions, shield/health agreement |
| Life and score | Death, respawn, kill/death totals, score limit and host-ended match agree |
| Lifecycle | Cancel, leave, new connection, another match; no stale objects, tokens or pending input |
| Budget | Load reserve met, no failed texture uploads, stable heap/socket cleanup and acceptable frame times |

Do not interpret a green host fixture suite as any of these observations. First
run in Flycast, then on a real BBA Dreamcast. Modem / DreamPi and WAN are separate
qualifications; DCE dial-up success does not qualify this TCP/UDP native path.

## Which implementations?

The interface targets a protocol, not a brand. A Chupathingy or OpenCE player-host
is a candidate only when its actual wire version, complete settings, content,
slot limits and direct transport match. Vita or another fork may be a candidate
on a compatible hosting mode, but is not certified by that name. The inspected
Vita reference joins 41 but hosts its crossplay games as 32, so it is not a v41
POC host merely because its clients can join v41 games. Retail Halo PC/Custom
Edition, MCC and retail Xbox system-link are not implied targets.

## Server list: now and next

**Scope update, 2026-11-06:** The owner requires the public catalog integrated, including a working native route from an eligible public row. This direct-LAN runbook remains an early gameplay test, not completion of the public-catalog POC. Follow the [target design](CHUPATHINGY_TARGET_DESIGN.md) and [handover](HANDOVER_CHUPATHINGY_20261106.md).

Now: CROSSPLAY OFF uses the existing signed DCE directory/relay. CROSSPLAY ON
uses explicit direct-IP join for controlled testing. There is NO automatically
populated Chupathingy in-game browser in this checkpoint.

Next, a separate native catalogue can merge LAN advertisements, configured
direct hosts, and Chupathingy's HTTPS Delta List. The inspected public list is
`/v1/games.txt?fields=24&coop=1`; it carries Chupathingy and some OpenCE entries.
Chupathingy's own client also supplements it with broker listings. Normalize and
deduplicate by host/session identity and route, expire stale records, show the
implementation/version/map/occupancy, and retain a concrete disabled reason for
unsupported entries. Revalidate actual advertisements/settings when joining.

Public listings contain invites/tunnel routing, not necessarily a directly
reachable native TCP/UDP endpoint. Fetching a row does not implement the tunnel.
Until an audited native tunnel path exists, invite-only entries must remain
unjoinable. Never put native packets on DCE relay channels, treat the tunnel's
UDP 2302 as native TCP/UDP 5150, or mark arbitrary matching version numbers as
qualified. A later catalogue service would handle metadata, not run the game.

References (pinned, protocol/source research only):
- Chupathingy a693af69: docs/delta.md, Delta List and Auto-announce;
  port/linux/src/browser.c and port/linux/include/halo_port_limits.h.
- Vita cbcdbe8c: port/linux/include/network_wire.h; docs/opence-net41-spec.md.
- Existing DCE native contract: OpenCE 899219cc, source citations in opence_*.

## Evidence recorded in this phase

Recovery CI run 42222275852: 17 modules, 99 tests total, 8 prerequisite skips,
91 passing; no failed modules. Build-OFF source identity checked in ten guarded
shared files. Runtime source committed by CI only after those checks passed.
The test-kit tests use synthetic stages and ELF fixtures, not real game assets.
Target compilation/linking, a packaged CDI, real-host gameplay and hardware
resource measurements are still required. Do not label this a tested release.
