# Handover: optional native crossplay and public catalog

**Prepared:** 2026-11-06
**Repository:** `lamb2k/dc-halo`
**Working branch:** `feature/chupathingy-crossplay-spike`
**Last remote head verified for this handover:** `270a13ba3c50980cbd92b65a89a7a07ca247546c`
**Original integration base:** Build 14 `3855458d1c9afa33487b23b2b91b3dfea01f379d`.

## Read this first

The owner explicitly requires the **public catalog integrated**, including a usable route from a compatible listed game into native play. It is not an optional later enhancement. The [target design](CHUPATHINGY_TARGET_DESIGN.md) defines that requirement and the boundaries. This is a documentation handover, not evidence that the catalog has been implemented.

Keep existing DCE v7 multiplayer. Use the native engine and native protocol adapter when CROSSPLAY is enabled. Do not restart the project from the old `feature/pvp-modern` snapshot, replace it with an N64-style PC companion, or redo working DCE discovery/relay/gameplay. Do not merge into Build 14 or `main`, force-push, deploy a service, publish game assets or change release/version credit without separate approval. Commit and push scoped checkpoints as work progresses when authenticated write capability is available.

The existing implementation through `270a13ba` was already on the remote. In the handover-authoring session, only read actions were exposed by GitHub; therefore the new documentation must be checked into the branch separately unless a later verified commit explicitly contains it. Do not mistake a local package or patch for a pushed commit.

## 1. Confirmed state at the inspected head

| Area | Evidence / limitation |
|---|---|
| Native runtime | `d1fed8bc9e6920d89bfce1beb6b6481942426bf6` integrated native tick/movement, prediction, weapons, objects, authority and damage reports onto Build 14. |
| Build/runtime opt-in | `MP_CHUPATHINGY=0` default; ON requires `MP_OPENCE=1` and `MP_OPENCE_WORLD_PROBE=1`, plus menu CROSSPLAY. |
| Discovery in the game | CROSSPLAY ON currently bypasses the browser for direct-address join. Public catalog and native invite/tunnel join are **not implemented**. |
| Native gameplay profile | v41, one PC player-host plus one DCE client, two advertised slots, Xbox Blood Gulch, on-foot Slayer, AR/pistol starts, no map weapons/vehicles. |
| v32 | Admission/session tools support a v32 layout; native gameplay transport is still v41-only. Do not imply v32 matches work. |
| Test preparation | `03c8d630ef7049143a2f461392e9df8b50daea58` added private staging, SH ELF checks, make-option tests and a hardware runbook. |
| Host CI | Run `42224483692` at `270a13ba` completed successfully. Integrated runtime report: 99 tests, 91 passes and 8 prerequisite skips across 17 modules. Stage/ELF/build-option and source-privacy steps also succeeded; they are not target boots. |
| OFF isolation | Ten guarded shared files reconstruct the exact pre-recovery source with the build flag OFF. This is not linked-binary identity or a runtime-OFF performance measurement. |
| SH-4 smoke | Run `42224483761` failed: 19/20 selected objects compiled, including all 15 native network objects; `level.c` failed with `kos/mm.h` missing in the downloaded GCC 15.1.0/KOS 2.2.1 environment, both OFF and ON. |
| Target/real play | No full linked POC executable, packaged bootable CDI, Flycast crossplay match or physical Dreamcast crossplay match verified by this phase. |

The 96 KiB native-state limit is a compile-time ceiling. The existing load gate is 2 MiB main RAM / 448 KiB VRAM. Actual linked footprint, peak transient memory, sustained reserve, socket cleanup and target frame cost are still open.

Evidence links: [host CI](https://github.com/lamb2k/dc-halo/actions/runs/42224483692), [SH-4 smoke](https://github.com/lamb2k/dc-halo/actions/runs/42224483761), [runtime recovery CI](https://github.com/lamb2k/dc-halo/actions/runs/42222275852). Artifacts expire; preserve textual outcomes and hashes in the project before relying on them later.

## 2. Resume safely

Read `AGENTS.md`, `LEADAGENT.md`, `docs/plans/FEATURE_GAPS.md` F-PVP-CHUPATHINGY, the target design, and [CHUPATHINGY_HARDWARE_TEST.md](CHUPATHINGY_HARDWARE_TEST.md). Inspect current remote work rather than assuming this snapshot is latest:

```sh
git status --short
git fetch origin
git log -8 --oneline origin/feature/chupathingy-crossplay-spike
git diff --stat 270a13ba3c50980cbd92b65a89a7a07ca247546c..origin/feature/chupathingy-crossplay-spike
```

Use a clean, dedicated working copy of this branch; preserve uncommitted work and coordinate shared-file ownership before editing. No automatic reset, stash deletion or blanket cherry-pick. `tools/net/chupathingy_runtime_receipt.json` records historical recovery provenance. **Do not reapply `recover_chupathingy_runtime.py` over the integrated tree.** It intentionally refuses a second application.

## 3. Immediate workstreams

### A. Unblock the target build

Use the SDK revision/configuration from the project's working local build, not an arbitrarily newer release. Inspect `KOS_BASE` and its headers; establish why the smoke SDK lacks `kos/mm.h`. Pin the correct dependency in CI. Do not add a fake header, stub `mm_sbrk`, remove the memory gate or change gameplay just to obtain a green compile.

Compile OFF and ON with the same compiler, SDK and flags, including `level.c`, the menu integration and every native object. Separate pre-existing SDK failures from POC errors. Then link the whole MP ELF, run the ELF/symbol checker and record text/data/BSS plus measured native-state size. A set of successful object files is not a linked executable.

### B. Implement the public provider and existing browser integration

Start this alongside A; it is required scope. Pin and capture the catalog schema from the target-design references. Build an independently implemented, bounded parser and recorded synthetic/live fixtures. Add a worker-only HTTPS provider using certificate/hostname checks and a fixed public endpoint. Keep the signed DCE provider's verification path unchanged.

Inspect these exact integration points:

| File / symbol | Required change or guard |
|---|---|
| `src/menu.c`, FIND MATCH / JOIN branch | Replace the POC's CROSSPLAY-ON direct-page bypass with the existing `PAGE_MP_BROWSER`; retain DIRECT CONNECT as the second action. Preserve the POC-OFF branch exactly. |
| `src/net/menu_net.c:menu_directory_refresh` | Replace the current POC early return with the public provider when CROSSPLAY is ON. Do not invoke DCE account enrollment just to browse. Check native-session/lobby lifetime before dispatch. |
| `src/net/menu_net.c:menu_directory_join` | It currently selects DCE entries only. Add explicit native selection/route dispatch; never cast an invite row into `directory_dce_entry_t`. |
| `src/net/directory_browser.h`, `src/menu_draw.c:page_mp_browser` | Model version, provider/route and disabled reason without falsely marking rows joinable. Preserve stable selected identity across refresh. Reuse the current visual design. |
| `src/net/directory_runtime.c` | Reuse serialized worker/poll/cancel/drain discipline. Keep catalog rows separate from the signed native/DCE response schemas. |
| `src/net/directory_fetch.c`, `directory_http.*` | The existing reader expects signed directory responses. Introduce a narrow TLS-authenticated public-GET policy; do not globally suppress signatures or certificate-time checks. |
| `mk/mp.mk`, `mk/directory.mk` | Compile new provider objects only behind the POC feature; propagate flags consistently and invalidate stale objects when options change. |
| `tools/net/check_chupathingy_runtime.py` | Preserve meaningful build-OFF identity checks. Change code inside the existing POC guards or add equivalent tested isolation; do not delete checks to accommodate drift. |

The current browser shows 16 rows, signed response storage is 16 KiB, the directory worker has a 32 KiB stack, and native directory records are not the public TSV format. Budget the new provider explicitly. No new full-response static allocation without an offset/review; release all catalog/TLS work before native content loading.

The public feed is anonymous, but secure TLS still needs local entropy and time. Handle missing prerequisites clearly. Never send the public service DCE private identity, VMU entropy or enrollment credentials. The actual feed was not retrievable in this authoring environment; do not promote synthetic fixtures to live-service acceptance.

### C. Implement listed-game resolution, not just list display

Read and pin the native invite/signaling/tunnel contract before coding. Store the complete invite, route family and source identity. Verify that the resolved route belongs to the selected game, then recheck its actual advertisement, capacity, settings and content. Reuse `opence_transport` / `opence_session` / `opence_lobby`; do not build a second game engine or silently reroute through DCE's UDP relay.

Until this exists, invite-only rows must say why they cannot join. That interim browser checkpoint is useful, but **does not close the public-catalog requirement**. Public dedicated servers and larger sessions also remain disabled until their distinct roster/authority/slot profiles are implemented and tested. No name-based claim that Chupathingy, OpenCE, Vita or every fork automatically works.

## 4. Scoped commit sequence

| Checkpoint | Deliverable | Required evidence |
|---|---|---|
| 1 | SDK alignment and actual SH-4 integration build | OFF/ON compile logs, linked ELF and footprint; no fake SDK shims. |
| 2 | Public TSV parser, normalized records and compatibility policy | Older/extended records, unknown versions, malformed integers/UTF-8, duplicate invites, oversized lines/body, capacity/map/mode and missing-field tests. |
| 3 | HTTPS worker + existing in-game public browser | TLS/clock/entropy failures, worker cancellation/drain, stale generations, refresh throttling, bounded memory, runtime-OFF zero requests, signed-DCE regressions. |
| 4 | Native invite resolution and route adapter | Correct peer/session binding, direct/tunnel distinction, bad/stale invite handling, timeout/cancel/teardown; no fabricated addresses. |
| 5 | Private Flycast and BBA end-to-end test | Select a genuine compatible catalog row, join, load, move, fight, die/respawn, score and end/leave cleanly; both sides' logs and hashes. |
| 6 | Additional profiles and polish | Dedicated hosts, more native slots, other versions/maps/modes, broker supplementation or modem only after separate budgets and evidence. |

Checkpoint 1 and parser/provider development can run in parallel with clear ownership. Keep every commit mergeable, update the canonical tracker/index, push to this branch only, and verify the remote SHA. Do not treat the table as permission to publish a service or expose a test lobby publicly without owner approval.

## 5. Run tests and build the private test image

Host checks on a configured checkout:

```sh
python tools/net/check_chupathingy_runtime.py --report build/chupa-runtime-tests.json
python -m unittest discover -s tests -p 'test_chupathingy_*.py' -v
python -m unittest tests.test_no_local_paths -v
```

Add catalog tests to CI, rather than relying only on the existing discovery/admission suite. Run affected directory/menu/HTTP tests for provider work. Prerequisite skips remain visible. Run the full project suite in ten shards before a numbered image or merge, as the repository requires.

After the SDK/build gate passes, follow the existing hardware runbook. The key commands are:

```sh
IMAGE="$(python tools/build_number.py name --content multiplayer)"
python -m tools.net.chupathingy_testkit prepare \
  --stage "<existing-staged-disc>" --out "<new-private-poc-stage>" \
  --source-map "<original-xbox-maps>/bloodgulch.map" \
  --weapons-json "<bloodgulch-bake>/weapons.json" --image "out/$IMAGE"
make mp-elf MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1
python -m tools.net.chupathingy_testkit check-elf out/halo-dce-mp.elf
# Package only after required tests and build-number/source checks:
make mp-disc MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1 \
  MP_DISC_ASSETS="<new-private-poc-stage>" MP_CDI_OUT="out/$IMAGE" \
  MP_SERIAL_VERBOSE=1 MP_PADDING=0
```

Use legally supplied private assets and a fresh stage; never overwrite an existing image. Keep original source maps out of the staged disc. Record source SHA, clean build flags, toolchain/SDK pins, image hash and both peers' versions. The admission tool can test the controlled LAN host first, but it does not prove gameplay and must leave the two-slot lobby before the console joins.

First qualify direct LAN movement/combat so catalog or tunnel failures do not hide gameplay defects. Then exercise the **public-row selection path**. Use Flycast BBA first and physical BBA next. The guest's loopback address is not the PC host. Leave router/firewall changes, public-host publication, deployment and modem qualification to explicit authorized steps.

## 6. Required handback from the next agent

Report the pushed branch/head and changed paths; tests passed versus skipped; actual compile versus link versus boot results; SDK pin and the disposition of `kos/mm.h`; catalog source/schema/fetch evidence; route-resolution status; genuine joinable profiles and disabled reasons; memory/stack/VRAM/AICA measurements; and remaining blockers. Never summarize this as simply “crossplay works” from a successful lobby handshake.

The final POC bar is: **CROSSPLAY OFF remains ordinary DCE; CROSSPLAY ON displays the public catalog and can join a compatible listed host into a real, measured native match on Flycast and Dreamcast BBA.** Until that evidence exists, F-PVP-CHUPATHINGY remains PARTLY.

## 7. Test host (added 2026-11-06)

**The official server runs on the VPS, not this PC:** "Halo Dreamcast Edition Official", shown as "Halo Dreamcast" on the wire because the listing name is cut at 15 characters. Its README is in the lane's evidence folder under `vps-official`.

`halo-test-server.py` in the lane's evidence folder runs unmodified OpenCE `--server` on this PC. It is LAN only, unless switched with `halo-test-server.py public`, and strangers may join while it is public. Use a per-run host on another port or address for a clean lobby.

- **Use:** `start`, `status`, `stop`. Start it from PowerShell `Start-Process`, because a shell `timeout` wrapper kills it.
- **Address:** read at run time; port 5150. It refuses to start if the port is taken.
- **Serving check:** owned TCP and UDP listeners, the log row `INFO server: ready`, and no `could not host`.
- **Start-up warning:** one `the game's server stopped: hosting again` comes from OpenCE's start-up state machine and it re-hosts within seconds. The script waits for that to settle. Unmodified OpenCE is the point, so it is not patched.
- **Test overlays:** the host address is the Windows LAN address. An address worked out inside WSL is WSL's own and reaches nothing (a search with rx=0).
