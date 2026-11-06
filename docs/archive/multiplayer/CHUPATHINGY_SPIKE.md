# Optional Chupathingy crossplay POC

Status: PARTLY, 2026-11-06. Branch `feature/chupathingy-crossplay-spike`,
from Build 14 `3855458d1c9afa33487b23b2b91b3dfea01f379d`.
Native gameplay integration was committed at `d1fed8bc` after recovery CI passed.
No merge to Build 14/main, service deployment, release image or version credit.

**Build and test instructions:** [First Flycast / Dreamcast test](CHUPATHINGY_HARDWARE_TEST.md).
The canonical tracker is `docs/plans/FEATURE_GAPS.md`, row F-PVP-CHUPATHINGY.

**Owner requirement, 2026-11-06:** Public catalog browsing and native invite-route joining are required POC scope, not an optional later enhancement. See [target design](CHUPATHINGY_TARGET_DESIGN.md) and [next-steps handover](HANDOVER_CHUPATHINGY_20261106.md). They describe work still required; the current runtime remains direct-address only.

## Architecture and current scope

Keep DCE's native renderer/engine and DCE v7 multiplayer. Use the existing native
OpenCE protocol adapter when CROSSPLAY is explicitly enabled; do not require an
N64-style PC simulation companion. The Vita per-game protocol approach is the
reference, not a replacement engine or a blanket compatibility claim.

Build 14's eight player slots, four-console limit, bots, modes, vehicles and
reconnect path remain the ordinary DCE mode. The constrained native POC has its
own two-player Xbox Blood Gulch on-foot Slayer scope. Those limits do not reduce
DCE's multiplayer capabilities.

| Layer | State |
|---|---|
| Original discovery probe | Host-only `chupathingy_probe.py`; explicit OFF makes no query; discovery is not admission |
| Admission harness | `chupathingy_admission.py`, real local/LAN UDP/TCP plus native C codec, version 32/41 admission layouts; no fake precache/loaded |
| Gameplay runtime | Recovered native ticks, prediction, weapon state, object binding, authority and reports; compiled only with MP_CHUPATHINGY=1 |
| Runtime selection | Existing PC CROSSPLAY toggle; ON opens direct address join, no DCE directory query; OFF retains the DCE path |
| Gameplay contract | Network 41 only; complete settings and private source-content validation required |
| Build preparation | Fresh private stage + OCID/OCCT/DPM1 via existing exporter; explicit POC flags and static SH ELF/symbol checker |
| Public server browser | Not implemented in-game; direct LAN first. Delta List/broker metadata and native invite tunnelling are separate work |
| Acceptance | Real-host rendered play, actual SH-4 target build/link, hardware and sustained resource measurements remain open |

## Isolation and resource gates

MP_CHUPATHINGY defaults to 0. ON requires MP_OPENCE=1 and
MP_OPENCE_WORLD_PROBE=1; the runtime menu opt-in remains required. Native match
state is allocated only for native play, with a 96 KiB compile-time ceiling.
The end-load gate checks at least 2 MiB main RAM and 448 KiB VRAM before LOADED.
Actual SH-4 state/text/stack, socket lifetime and runtime CPU remain unmeasured.

Recovery CI compared the build-OFF source with the exact pre-recovery source in
ten guarded shared files. It did not measure linked-image byte identity. The
archived recovery receipt names the input/checkpoint and generated source hashes;
it is historical provenance, not permission to overwrite later changes. The
one-shot recovery script refuses reapplication after that receipt exists.

## Evidence

Recovery CI run 42222275852 passed 17 affected test modules: 99 tests total,
91 passed and eight prerequisite skips. Fixtures cover native simulation-tick
ownership, authority, controls, prediction, reports, weapons, session/content,
transport, synthetic admission and explicit opt-in. The skips are visible in
CI; missing private assets/upstream oracles are not counted as qualified.

The first commit's 20 discovery tests and the next checkpoint's lifecycle /
admission tests remain in CI. New stage and ELF tests use synthetic files, not
Microsoft assets. The makefile tests are command-line dry runs, not compilation.
No Chupathingy process with a real map, Flycast match or physical Dreamcast was
run by this phase. Follow the test guide to collect those observations.

## Protocol and server-list references

- Chupathingy `a693af691945cf3941dd8e7a7c2242e783e8fdbd`: docs/delta.md,
  especially Delta List and Auto-announce; port/linux/src/browser.c;
  port/linux/include/delta.h and halo_port_limits.h.
- Vita `cbcdbe8c76430cfb61eb4fbf0e465f01d7503d28`:
  port/linux/include/network_wire.h and docs/opence-net41-spec.md.
  Version-specific client support does not imply the same hosting version.
- DCE native source contract: OpenCE `899219cc`; source citations remain in
  opence_* and the preserved native checkpoint `30554daf`.

No Vita or Chupathingy implementation source is imported by these changes.
Delta's optional extensions, public catalogue, routing, and game protocol are
separate. A matching version/map label is not peer authentication, map identity,
settings validation or a playable match. Never silently downgrade or relabel a
host's version, enable unimplemented capabilities, or bypass actual readiness.
