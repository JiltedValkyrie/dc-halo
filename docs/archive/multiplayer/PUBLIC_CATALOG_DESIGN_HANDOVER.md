# Public catalog design handover (patch text)

The `.patch.gz` from PR #55 head 3a46e2b0, kept as text (PR #55 review, decision 4). It patches docs only. To apply, copy the block out and run `git apply`.

````diff
diff --git a/docs/archive/multiplayer/CHUPATHINGY_HARDWARE_TEST.md b/docs/archive/multiplayer/CHUPATHINGY_HARDWARE_TEST.md
index 8761dfb..be34ac8 100644
--- a/docs/archive/multiplayer/CHUPATHINGY_HARDWARE_TEST.md
+++ b/docs/archive/multiplayer/CHUPATHINGY_HARDWARE_TEST.md
@@ -148,6 +148,8 @@ Edition, MCC and retail Xbox system-link are not implied targets.
 
 ## Server list: now and next
 
+**Scope update, 2026-11-06:** The owner requires the public catalog integrated, including a working native route from an eligible public row. This direct-LAN runbook remains an early gameplay test, not completion of the public-catalog POC. Follow the [target design](CHUPATHINGY_TARGET_DESIGN.md) and [handover](HANDOVER_CHUPATHINGY_20261106.md).
+
 Now: CROSSPLAY OFF uses the existing signed DCE directory/relay. CROSSPLAY ON
 uses explicit direct-IP join for controlled testing. There is NO automatically
 populated Chupathingy in-game browser in this checkpoint.
diff --git a/docs/archive/multiplayer/CHUPATHINGY_SPIKE.md b/docs/archive/multiplayer/CHUPATHINGY_SPIKE.md
index a2d02ed..88eeded 100644
--- a/docs/archive/multiplayer/CHUPATHINGY_SPIKE.md
+++ b/docs/archive/multiplayer/CHUPATHINGY_SPIKE.md
@@ -8,6 +8,8 @@ No merge to Build 14/main, service deployment, release image or version credit.
 **Build and test instructions:** [First Flycast / Dreamcast test](CHUPATHINGY_HARDWARE_TEST.md).
 The canonical tracker is `docs/plans/FEATURE_GAPS.md`, row F-PVP-CHUPATHINGY.
 
+**Owner requirement, 2026-11-06:** Public catalog browsing and native invite-route joining are required POC scope, not an optional later enhancement. See [target design](CHUPATHINGY_TARGET_DESIGN.md) and [next-steps handover](HANDOVER_CHUPATHINGY_20261106.md). They describe work still required; the current runtime remains direct-address only.
+
 ## Architecture and current scope
 
 Keep DCE's native renderer/engine and DCE v7 multiplayer. Use the existing native
diff --git a/docs/archive/multiplayer/CHUPATHINGY_TARGET_DESIGN.md b/docs/archive/multiplayer/CHUPATHINGY_TARGET_DESIGN.md
new file mode 100644
index 0000000..381e9f4
--- /dev/null
+++ b/docs/archive/multiplayer/CHUPATHINGY_TARGET_DESIGN.md
@@ -0,0 +1,132 @@
+# Native crossplay: target design
+
+**Decision date:** 2026-11-06
+**Owner requirement:** Public catalog integration is part of the target POC, not an optional follow-up.
+**Implementation baseline:** `lamb2k/dc-halo`, `feature/chupathingy-crossplay-spike`, `270a13ba3c50980cbd92b65a89a7a07ca247546c`.
+
+This document defines the target. It does **not** say the public catalog or its invite transport is implemented. The baseline has an opt-in, direct-address native gameplay integration and host tests, but no verified bootable crossplay image. Read the [handover](HANDOVER_CHUPATHINGY_20261106.md) for evidence and execution order. The only status tracker remains `docs/plans/FEATURE_GAPS.md`, F-PVP-CHUPATHINGY.
+
+## 1. User experience and completion bar
+
+With **PC CROSSPLAY OFF**, FIND MATCH, direct joining, DCE v7, the signed DCE directory, its relay, modes, bots, vehicles and current limits retain their existing behavior.
+
+With **PC CROSSPLAY ON**, FIND MATCH > JOIN opens a **live public crossplay catalog in the existing server-browser screen**. It shows real games, map, game type, occupancy, announced protocol version, and a meaningful availability reason. REFRESH and DIRECT CONNECT remain available. Selecting an eligible listed game resolves its native invite/route, joins the host and reaches the same native gameplay path used by direct-connect testing.
+
+**A populated list alone is not the completed catalog feature.** A compatible, owner-approved public listing must be selectable through to a real match. An invite-only row remains disabled until its actual transport is implemented. Do not manufacture an IP address, offer a nonfunctional JOIN button, or imply all public games are supported.
+
+Direct-IP is a diagnostic fallback and an early test gate, not the final crossplay discovery experience. Keep a native Dreamcast renderer and simulation; no required PC simulation companion and no replacement of working DCE netplay.
+
+## 2. One game implementation, separate discovery and transport
+
+| Layer | Reuse / target responsibility |
+|---|---|
+| Mode selection | Existing CROSSPLAY control; latch backend, version and capability profile for the connection/match. No mid-match switch or silent downgrade. |
+| Browser presentation | Existing `PAGE_MP_BROWSER`, `menu_directory_*` hooks and list/card layout. Stable row identity across refreshes. |
+| DCE provider | Existing signed directory and DCE relay, unchanged when CROSSPLAY is OFF. |
+| Public native provider | New bounded reader of Chupathingy's machine-readable public catalog; no DCE enrollment/signing identity sent to it. |
+| Normalized record | Source, full invite/session identity, metadata, announced version, age, route kind and compatibility reason. A listing is discovery data, not a gameplay ticket. |
+| Native route | Explicit direct TCP/UDP route, or an audited native invite/tunnel route. Both feed the existing native session adapter. |
+| Admission / content | `opence_transport`, `opence_session`, `opence_content` and real loader gates. Fresh advertisement/settings/content checks after selection. |
+| Gameplay | Existing `opence_lobby`, world/object bindings, native ticks, prediction, weapons, authority and reports. Keep one owner for each lifecycle and simulation state. |
+
+`chupathingy_flow` and the admission tools are host-side POC components. Do not accidentally install a second lifecycle or replace the integrated `opence_lobby` path just because those helpers exist. Reuse or consolidate only after identifying the actual runtime call graph.
+
+## 3. Public catalog contract
+
+### Required source
+
+The inspected public endpoint is:
+
+```text
+https://stats.chupathingy.org/v1/games.txt?fields=24&coop=1
+```
+
+The contract was inspected at Chupathingy `a693af691945cf3941dd8e7a7c2242e783e8fdbd`, `port/linux/src/browser.c` and `docs/delta.md`. Fetch the machine-readable feed, not the website's rendered HTML. The feed contains Chupathingy and some OpenCE listings; it is not evidence that every implementation or session is included.
+
+The inspected format is tab-separated, one game per line. Field numbers below are **one-based**:
+
+| Fields | Meaning |
+|---|---|
+| 1–8 | Invite, name, map, engine, players, maximum players, open, network version |
+| 9–12 | Age, score limit, teams, roster |
+| 13–17 | Region, platform, hosting category, protocol family, machine summary |
+| 18–24 | Game-type text, capabilities, map title, map pack, map tag, playlist, OpenCE dedicated-server label |
+
+The inspected invite length is 64 characters. Confirm its encoding against the pinned invite implementation before accepting it for resolution. Do not put a truncated invite in the DCE directory's 17-byte ID and use it as a unique session key. Older replies may omit optional trailing fields. Unknown or absent metadata stays unknown; it must not create capabilities or a direct route.
+
+Revalidate the schema using an actual feed before claiming live integration. This handover session could not retrieve that endpoint from its execution environment; that is **not** evidence that the service is down. No live public response or public-session join was verified here.
+
+### Normalization and selection
+
+Keep full source identity and invite, display-safe strings, numeric fields with explicit bounds, and separate route/compatibility state. Deduplicate by the full authenticated/resolved identity where available, otherwise by full provider/invite identity; never name or map alone. Do not merge unrelated sessions because their labels match.
+
+Expose distinct outcomes: version unsupported, map unsupported, mode/rules unsupported, capacity too large, full, closed, stale, dedicated-host profile unqualified, invite transport unavailable, and candidate for admission. A candidate is not a verified-compatible game. Retain the latest selection by identity plus view generation; re-resolve it if refresh removes or changes the row.
+
+Keep unsupported public games visible with reasons, subject to the bounded view. Label a partial view as partial. An empty compatible subset is different from an empty catalog, a malformed response, a failed HTTPS request and an unavailable provider.
+
+### Runtime fetching
+
+Reuse the existing worker/poll lifecycle and HTTPS primitives where they fit. No DNS, blocking TLS, VMU I/O or parsing on the game/render thread. The worker publishes a completed generation; menu state is owned by the menu thread. Cancellation drains the worker before freeing storage or closing the shared link. No refresh or catalog worker during a native match.
+
+Initial **proposed** limits, to qualify against the real feed and target memory: 16 visible rows, a 4 KiB streaming line buffer, a 64 KiB response budget, at most 256 scanned rows, a five-second refresh throttle and a 90-second local freshness limit. These are design limits, not measured costs or upstream guarantees. Discard/diagnose an oversized row without retaining arbitrary text; reject an oversized/truncated document rather than presenting a fabricated complete list. Prefer streaming and early field skipping to copying large rosters that the UI does not use. Revise these limits from captured fixtures rather than silently clipping valid data.
+
+The signed DCE response limit is currently 16 KiB. Do not enlarge its global buffer or weaken its framing/authentication merely to accommodate the public provider. Keep public-provider buffering and policy separately bounded. Avoid another permanent thread or static full-response buffer.
+
+## 4. Trust, privacy and connectivity
+
+The public catalog is authenticated by **HTTPS certificate-chain and hostname verification**. This is not the DCE directory's Ed25519-signed response contract. Introduce an explicit, narrowly scoped public-GET policy; never globally permit unsigned DCE replies or reuse enrollment's relaxed-clock behavior. Existing DCE signatures, expiry and join-ticket checks remain intact.
+
+Use a properly provisioned CA trust anchor and trustworthy time. The console also needs real entropy for TLS, even for anonymous browsing. Reuse local entropy provisioning, but do not require a DCE server account merely to browse a public catalog. Never send the VMU private seed, DCE signing key, enrollment token, profile key or unrelated credentials. Missing CA, entropy and time need distinct, actionable failures. No insecure-TLS fallback.
+
+The catalog URL is fixed or deliberately configured. A row cannot supply a URL to fetch, executable code, a command, a certificate exception or a map-download destination. Bound and sanitize displayed names. Redact tokens, private keys and raw invite payloads in diagnostics; keep enough source/version/route information to debug.
+
+**Catalog lookup and invite transport are different components.** A 64-character invite is not an IPv4 address. Implement its native key/token resolution, signaling, endpoint verification and transport framing from an audited pinned contract. Route identity must remain bound to the selected game. Reject unsupported route types rather than silently attempting unrelated endpoints. Do not contact arbitrary loopback, metadata-service, broadcast or multicast addresses supplied by untrusted catalog text.
+
+Never send OpenCE/Chupathingy traffic through a DCE v7 relay allocation. Do not treat a tunnel's UDP port as the host's native TCP/UDP port. Public NAT traversal and relay fallback require their own proof, including cancellation and teardown. A metadata proxy is an optional future implementation choice—not a required PC game-simulation process and not authorized for deployment by this document.
+
+## 5. Compatibility is protocol-based, not brand-based
+
+| Host / implementation | Current evidence and target policy |
+|---|---|
+| Chupathingy player-host using the audited v41 contract | First native gameplay candidate; real paired play remains unverified. Confirm the actual advertisement, not a release label. |
+| OpenCE v41 player-host | Candidate under the same complete content, settings, slot and transport contract; qualify independently. |
+| Version 32 | Host-side admission layouts exist. Current integrated gameplay remains v41-only. Admission success must not unlock v32 play. |
+| Vita / another fork | Eligible only when its **hosting** version and behavior match a qualified profile. The inspected Vita can join v41 while hosting crossplay as v32; client support is not host support. |
+| Native dedicated servers | Outside the initial two-machine player-host profile. Add explicit machine/roster/authority qualification before enabling those rows. |
+| Retail Halo PC / Custom Edition, MCC, retail Xbox system-link | Not implicitly supported by the shared OpenCE adapter. Distinct protocols and map formats require their own implementation. |
+
+Initial playable scope remains two advertised player slots, one PC player-host and one Dreamcast client, Xbox Blood Gulch, audited on-foot Slayer settings, AR/pistol starts, no map weapons or vehicles. Keep full source-content provenance and loader checks. Do not disable validation to populate the joinable list.
+
+Many real public servers may fall outside this scope. Public discovery should still show them truthfully. Use an existing compatible listed host, or an explicitly owner-approved controlled listed host, for end-to-end qualification. Do not auto-publish or reconfigure a public server as a side effect of browsing.
+
+Chupathingy may change its announced legacy version through its own compatibility tables. DCE must use its own audited per-version capability matrix and latch the chosen profile for the session. Do not copy a broad upstream version range into DCE or relabel unsupported hosts as v41.
+
+## 6. Memory, defaults and non-regression
+
+`MP_CHUPATHINGY=0` remains the release default. Building the feature ON requires the existing native build flags; the runtime CROSSPLAY choice remains required. Runtime OFF must not start a public request, allocate catalog state, enroll a device or create a native session. Compiling the feature ON can increase linked text even while runtime OFF; measure it honestly.
+
+The existing native match-state **ceiling** is 96 KiB, not its measured usage. The native load checks require at least 2 MiB free main RAM and 448 KiB free VRAM. Catalog storage must drain/release before loading the match and must not spend those reserves. A public browser must add no texture or audio assets; expected incremental VRAM/AICA is zero, subject to target verification. Report actual text, BSS, heap, worker stack, TLS peak and frame cost before acceptance. No permanent-memory increase is accepted without the project's required budget offset/review.
+
+Preserve DCE player limits and its modem behavior. Do not infer native TCP/UDP modem support from successful DCE DreamPi tests. Native BBA/Flycast, real BBA hardware, WAN invite routes and modem are separate qualifications.
+
+## 7. Required delivery gates
+
+| Gate | Evidence required |
+|---|---|
+| A. Target build | Correct project SDK; OFF and ON compile; linked SH ELF passes the existing checker; real footprint recorded. |
+| B. Catalog parser and provider | Versioned/older/extended TSV fixtures, malformed/overflow/duplicate/oversized inputs, TLS failures, cancellation, refresh throttling and freshness tests. Signed DCE tests remain unchanged. |
+| C. In-game catalog | CROSSPLAY ON shows real public rows in Flycast; OFF makes zero public requests; errors and disabled reasons are accurate; selection stays bound to the row identity. |
+| D. Listed-game route | A compatible public row resolves through its actual invite route. No invented address or DCE relay reuse. Wrong-peer, stale-invite, timeout and cancellation tests pass. |
+| E. Real match | Listed-game join reaches actual loading/object synchronization, bidirectional movement and combat, death/respawn, matching score and clean end/leave/rejoin. No fabricated READY/LOADED. |
+| F. Dreamcast and release | Real BBA run, sustained budgets/cleanup, ordinary DCE regression, required reviews and explicit merge approval. Full ten-shard tests before image/merge. |
+
+A direct-address match can establish the gameplay portion of E early, but it does not satisfy D. Catalog implementation may proceed in parallel with the SDK/build fix. Do not park it as optional once direct-IP testing works.
+
+## References
+
+- [Baseline source](https://github.com/lamb2k/dc-halo/tree/270a13ba3c50980cbd92b65a89a7a07ca247546c), especially `src/net/directory_*`, `src/net/opence_*`, `src/menu.c`, `src/menu_draw.c` and `mk/mp.mk`.
+- [Pinned public catalog contract](https://github.com/ChupathingyCE/chupathingyce/blob/a693af691945cf3941dd8e7a7c2242e783e8fdbd/port/linux/src/browser.c), `parse_game` and `update_list`; [Delta List and version announcements](https://github.com/ChupathingyCE/chupathingyce/blob/a693af691945cf3941dd8e7a7c2242e783e8fdbd/docs/delta.md).
+- [Pinned Vita per-game wire reference](https://github.com/BirchWoodGod/halo-ce-vita/blob/cbcdbe8c76430cfb61eb4fbf0e465f01d7503d28/port/linux/include/network_wire.h).
+- Existing native behavior contract: OpenCE `899219cc0a14b03bc12f0517a1e9ee4c37158af8`, cited in the adapter source.
+
+These references describe protocol facts and behavior, not permission to copy implementation code. Review source licenses before reuse. No upstream implementation is imported by this documentation change.
diff --git a/docs/archive/multiplayer/HANDOVER_CHUPATHINGY_20261106.md b/docs/archive/multiplayer/HANDOVER_CHUPATHINGY_20261106.md
new file mode 100644
index 0000000..4ae7b12
--- /dev/null
+++ b/docs/archive/multiplayer/HANDOVER_CHUPATHINGY_20261106.md
@@ -0,0 +1,133 @@
+# Handover: optional native crossplay and public catalog
+
+**Prepared:** 2026-11-06
+**Repository:** `lamb2k/dc-halo`
+**Working branch:** `feature/chupathingy-crossplay-spike`
+**Last remote head verified for this handover:** `270a13ba3c50980cbd92b65a89a7a07ca247546c`
+**Original integration base:** Build 14 `3855458d1c9afa33487b23b2b91b3dfea01f379d`.
+
+## Read this first
+
+The owner explicitly requires the **public catalog integrated**, including a usable route from a compatible listed game into native play. It is not an optional later enhancement. The [target design](CHUPATHINGY_TARGET_DESIGN.md) defines that requirement and the boundaries. This is a documentation handover, not evidence that the catalog has been implemented.
+
+Keep existing DCE v7 multiplayer. Use the native engine and native protocol adapter when CROSSPLAY is enabled. Do not restart the project from the old `feature/pvp-modern` snapshot, replace it with an N64-style PC companion, or redo working DCE discovery/relay/gameplay. Do not merge into Build 14 or `main`, force-push, deploy a service, publish game assets or change release/version credit without separate approval. Commit and push scoped checkpoints as work progresses when authenticated write capability is available.
+
+The existing implementation through `270a13ba` was already on the remote. In the handover-authoring session, only read actions were exposed by GitHub; therefore the new documentation must be checked into the branch separately unless a later verified commit explicitly contains it. Do not mistake a local package or patch for a pushed commit.
+
+## 1. Confirmed state at the inspected head
+
+| Area | Evidence / limitation |
+|---|---|
+| Native runtime | `d1fed8bc9e6920d89bfce1beb6b6481942426bf6` integrated native tick/movement, prediction, weapons, objects, authority and damage reports onto Build 14. |
+| Build/runtime opt-in | `MP_CHUPATHINGY=0` default; ON requires `MP_OPENCE=1` and `MP_OPENCE_WORLD_PROBE=1`, plus menu CROSSPLAY. |
+| Discovery in the game | CROSSPLAY ON currently bypasses the browser for direct-address join. Public catalog and native invite/tunnel join are **not implemented**. |
+| Native gameplay profile | v41, one PC player-host plus one DCE client, two advertised slots, Xbox Blood Gulch, on-foot Slayer, AR/pistol starts, no map weapons/vehicles. |
+| v32 | Admission/session tools support a v32 layout; native gameplay transport is still v41-only. Do not imply v32 matches work. |
+| Test preparation | `03c8d630ef7049143a2f461392e9df8b50daea58` added private staging, SH ELF checks, make-option tests and a hardware runbook. |
+| Host CI | Run `42224483692` at `270a13ba` completed successfully. Integrated runtime report: 99 tests, 91 passes and 8 prerequisite skips across 17 modules. Stage/ELF/build-option and source-privacy steps also succeeded; they are not target boots. |
+| OFF isolation | Ten guarded shared files reconstruct the exact pre-recovery source with the build flag OFF. This is not linked-binary identity or a runtime-OFF performance measurement. |
+| SH-4 smoke | Run `42224483761` failed: 19/20 selected objects compiled, including all 15 native network objects; `level.c` failed with `kos/mm.h` missing in the downloaded GCC 15.1.0/KOS 2.2.1 environment, both OFF and ON. |
+| Target/real play | No full linked POC executable, packaged bootable CDI, Flycast crossplay match or physical Dreamcast crossplay match verified by this phase. |
+
+The 96 KiB native-state limit is a compile-time ceiling. The existing load gate is 2 MiB main RAM / 448 KiB VRAM. Actual linked footprint, peak transient memory, sustained reserve, socket cleanup and target frame cost are still open.
+
+Evidence links: [host CI](https://github.com/lamb2k/dc-halo/actions/runs/42224483692), [SH-4 smoke](https://github.com/lamb2k/dc-halo/actions/runs/42224483761), [runtime recovery CI](https://github.com/lamb2k/dc-halo/actions/runs/42222275852). Artifacts expire; preserve textual outcomes and hashes in the project before relying on them later.
+
+## 2. Resume safely
+
+Read `AGENTS.md`, `LEADAGENT.md`, `docs/plans/FEATURE_GAPS.md` F-PVP-CHUPATHINGY, the target design, and [CHUPATHINGY_HARDWARE_TEST.md](CHUPATHINGY_HARDWARE_TEST.md). Inspect current remote work rather than assuming this snapshot is latest:
+
+```sh
+git status --short
+git fetch origin
+git log -8 --oneline origin/feature/chupathingy-crossplay-spike
+git diff --stat 270a13ba3c50980cbd92b65a89a7a07ca247546c..origin/feature/chupathingy-crossplay-spike
+```
+
+Use a clean, dedicated working copy of this branch; preserve uncommitted work and coordinate shared-file ownership before editing. No automatic reset, stash deletion or blanket cherry-pick. `tools/net/chupathingy_runtime_receipt.json` records historical recovery provenance. **Do not reapply `recover_chupathingy_runtime.py` over the integrated tree.** It intentionally refuses a second application.
+
+## 3. Immediate workstreams
+
+### A. Unblock the target build
+
+Use the SDK revision/configuration from the project's working local build, not an arbitrarily newer release. Inspect `KOS_BASE` and its headers; establish why the smoke SDK lacks `kos/mm.h`. Pin the correct dependency in CI. Do not add a fake header, stub `mm_sbrk`, remove the memory gate or change gameplay just to obtain a green compile.
+
+Compile OFF and ON with the same compiler, SDK and flags, including `level.c`, the menu integration and every native object. Separate pre-existing SDK failures from POC errors. Then link the whole MP ELF, run the ELF/symbol checker and record text/data/BSS plus measured native-state size. A set of successful object files is not a linked executable.
+
+### B. Implement the public provider and existing browser integration
+
+Start this alongside A; it is required scope. Pin and capture the catalog schema from the target-design references. Build an independently implemented, bounded parser and recorded synthetic/live fixtures. Add a worker-only HTTPS provider using certificate/hostname checks and a fixed public endpoint. Keep the signed DCE provider's verification path unchanged.
+
+Inspect these exact integration points:
+
+| File / symbol | Required change or guard |
+|---|---|
+| `src/menu.c`, FIND MATCH / JOIN branch | Replace the POC's CROSSPLAY-ON direct-page bypass with the existing `PAGE_MP_BROWSER`; retain DIRECT CONNECT as the second action. Preserve the POC-OFF branch exactly. |
+| `src/net/menu_net.c:menu_directory_refresh` | Replace the current POC early return with the public provider when CROSSPLAY is ON. Do not invoke DCE account enrollment just to browse. Check native-session/lobby lifetime before dispatch. |
+| `src/net/menu_net.c:menu_directory_join` | It currently selects DCE entries only. Add explicit native selection/route dispatch; never cast an invite row into `directory_dce_entry_t`. |
+| `src/net/directory_browser.h`, `src/menu_draw.c:page_mp_browser` | Model version, provider/route and disabled reason without falsely marking rows joinable. Preserve stable selected identity across refresh. Reuse the current visual design. |
+| `src/net/directory_runtime.c` | Reuse serialized worker/poll/cancel/drain discipline. Keep catalog rows separate from the signed native/DCE response schemas. |
+| `src/net/directory_fetch.c`, `directory_http.*` | The existing reader expects signed directory responses. Introduce a narrow TLS-authenticated public-GET policy; do not globally suppress signatures or certificate-time checks. |
+| `mk/mp.mk`, `mk/directory.mk` | Compile new provider objects only behind the POC feature; propagate flags consistently and invalidate stale objects when options change. |
+| `tools/net/check_chupathingy_runtime.py` | Preserve meaningful build-OFF identity checks. Change code inside the existing POC guards or add equivalent tested isolation; do not delete checks to accommodate drift. |
+
+The current browser shows 16 rows, signed response storage is 16 KiB, the directory worker has a 32 KiB stack, and native directory records are not the public TSV format. Budget the new provider explicitly. No new full-response static allocation without an offset/review; release all catalog/TLS work before native content loading.
+
+The public feed is anonymous, but secure TLS still needs local entropy and time. Handle missing prerequisites clearly. Never send the public service DCE private identity, VMU entropy or enrollment credentials. The actual feed was not retrievable in this authoring environment; do not promote synthetic fixtures to live-service acceptance.
+
+### C. Implement listed-game resolution, not just list display
+
+Read and pin the native invite/signaling/tunnel contract before coding. Store the complete invite, route family and source identity. Verify that the resolved route belongs to the selected game, then recheck its actual advertisement, capacity, settings and content. Reuse `opence_transport` / `opence_session` / `opence_lobby`; do not build a second game engine or silently reroute through DCE's UDP relay.
+
+Until this exists, invite-only rows must say why they cannot join. That interim browser checkpoint is useful, but **does not close the public-catalog requirement**. Public dedicated servers and larger sessions also remain disabled until their distinct roster/authority/slot profiles are implemented and tested. No name-based claim that Chupathingy, OpenCE, Vita or every fork automatically works.
+
+## 4. Scoped commit sequence
+
+| Checkpoint | Deliverable | Required evidence |
+|---|---|---|
+| 1 | SDK alignment and actual SH-4 integration build | OFF/ON compile logs, linked ELF and footprint; no fake SDK shims. |
+| 2 | Public TSV parser, normalized records and compatibility policy | Older/extended records, unknown versions, malformed integers/UTF-8, duplicate invites, oversized lines/body, capacity/map/mode and missing-field tests. |
+| 3 | HTTPS worker + existing in-game public browser | TLS/clock/entropy failures, worker cancellation/drain, stale generations, refresh throttling, bounded memory, runtime-OFF zero requests, signed-DCE regressions. |
+| 4 | Native invite resolution and route adapter | Correct peer/session binding, direct/tunnel distinction, bad/stale invite handling, timeout/cancel/teardown; no fabricated addresses. |
+| 5 | Private Flycast and BBA end-to-end test | Select a genuine compatible catalog row, join, load, move, fight, die/respawn, score and end/leave cleanly; both sides' logs and hashes. |
+| 6 | Additional profiles and polish | Dedicated hosts, more native slots, other versions/maps/modes, broker supplementation or modem only after separate budgets and evidence. |
+
+Checkpoint 1 and parser/provider development can run in parallel with clear ownership. Keep every commit mergeable, update the canonical tracker/index, push to this branch only, and verify the remote SHA. Do not treat the table as permission to publish a service or expose a test lobby publicly without owner approval.
+
+## 5. Run tests and build the private test image
+
+Host checks on a configured checkout:
+
+```sh
+python tools/net/check_chupathingy_runtime.py --report build/chupa-runtime-tests.json
+python -m unittest discover -s tests -p 'test_chupathingy_*.py' -v
+python -m unittest tests.test_no_local_paths -v
+```
+
+Add catalog tests to CI, rather than relying only on the existing discovery/admission suite. Run affected directory/menu/HTTP tests for provider work. Prerequisite skips remain visible. Run the full project suite in ten shards before a numbered image or merge, as the repository requires.
+
+After the SDK/build gate passes, follow the existing hardware runbook. The key commands are:
+
+```sh
+IMAGE="$(python tools/build_number.py name --content multiplayer)"
+python -m tools.net.chupathingy_testkit prepare \
+  --stage "<existing-staged-disc>" --out "<new-private-poc-stage>" \
+  --source-map "<original-xbox-maps>/bloodgulch.map" \
+  --weapons-json "<bloodgulch-bake>/weapons.json" --image "out/$IMAGE"
+make mp-elf MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1
+python -m tools.net.chupathingy_testkit check-elf out/halo-dce-mp.elf
+# Package only after required tests and build-number/source checks:
+make mp-disc MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1 \
+  MP_DISC_ASSETS="<new-private-poc-stage>" MP_CDI_OUT="out/$IMAGE" \
+  MP_SERIAL_VERBOSE=1 MP_PADDING=0
+```
+
+Use legally supplied private assets and a fresh stage; never overwrite an existing image. Keep original source maps out of the staged disc. Record source SHA, clean build flags, toolchain/SDK pins, image hash and both peers' versions. The admission tool can test the controlled LAN host first, but it does not prove gameplay and must leave the two-slot lobby before the console joins.
+
+First qualify direct LAN movement/combat so catalog or tunnel failures do not hide gameplay defects. Then exercise the **public-row selection path**. Use Flycast BBA first and physical BBA next. The guest's loopback address is not the PC host. Leave router/firewall changes, public-host publication, deployment and modem qualification to explicit authorized steps.
+
+## 6. Required handback from the next agent
+
+Report the pushed branch/head and changed paths; tests passed versus skipped; actual compile versus link versus boot results; SDK pin and the disposition of `kos/mm.h`; catalog source/schema/fetch evidence; route-resolution status; genuine joinable profiles and disabled reasons; memory/stack/VRAM/AICA measurements; and remaining blockers. Never summarize this as simply “crossplay works” from a successful lobby handshake.
+
+The final POC bar is: **CROSSPLAY OFF remains ordinary DCE; CROSSPLAY ON displays the public catalog and can join a compatible listed host into a real, measured native match on Flycast and Dreamcast BBA.** Until that evidence exists, F-PVP-CHUPATHINGY remains PARTLY.
diff --git a/docs/multiplayer/INDEX.md b/docs/multiplayer/INDEX.md
index f82659a..9de8fe0 100644
--- a/docs/multiplayer/INDEX.md
+++ b/docs/multiplayer/INDEX.md
@@ -52,4 +52,4 @@ Halo 2 war games as arenas, modem netplay design. One row per item. Detail files
 
 | MP-DIR-DIAG | Publication diagnostics | Numeric phase/status/proof counters, cap8; source tests/review PASS, target/runtime pending | CODED | 2026-11-04 | [Detail](../archive/multiplayer/DIRECTORY_PUBLISH_DIAGNOSTICS.md) |
 
-| F-PVP-CHUPATHINGY | Optional native Chupathingy POC | Gated native runtime recovery and direct join; live gameplay and target qualification pending | PARTLY | 2026-11-06 | [POC](../archive/multiplayer/CHUPATHINGY_SPIKE.md) |
+| F-PVP-CHUPATHINGY | Optional native crossplay and public catalog | Native runtime integrated; public browse/invite join required; SDK, link and live-game gates open | PARTLY | 2026-11-06 | [POC](../archive/multiplayer/CHUPATHINGY_SPIKE.md), [target](../archive/multiplayer/CHUPATHINGY_TARGET_DESIGN.md), [handover](../archive/multiplayer/HANDOVER_CHUPATHINGY_20261106.md) |
diff --git a/docs/plans/FEATURE_GAPS.md b/docs/plans/FEATURE_GAPS.md
index af0e36b..931ce95 100644
--- a/docs/plans/FEATURE_GAPS.md
+++ b/docs/plans/FEATURE_GAPS.md
@@ -807,4 +807,4 @@ Open points: max humans (2 split vs 4 link); docs/archive/multiplayer/NETPLAY.md
 | F-NET-RELAY-CLIENT | Game relay client + no address on listed matches (needs feature/net-relay server) | PARTLY 2026-11-04. Host asks relay on PUT, hello 24 B each 10 s; guest signed join, then hello each 2 s until WELCOME; refused join falls back to listed address. HOST ADDRESS and JOIN address rows hidden for listed play. MP ELF +3,216 B text +32 B bss, no offset yet; 32 KiB stack + job heap only while joining. Host tests only; real relay, console, Flycast OPEN. New note text "Go back and REFRESH to try again." needs user OK. |
 | F-OUTPOST-NO-LEDGE-RECOVER | OUTPOST ledge recovery removed (her order 2026-11-03: "BACK ON THE LEDGE" after jumping down, take that fix out) | CODED 11-03, need boot. The fix (a player 6 m below a ledge, standing still 4 s, put back up, once per 20 s, banner line) is gone: firefight_recover_tick, its tick call and run reset, outpost_recover.h, its host test and the GAME_GUIDE line. OpenCE has no such rule, so the departure ends: a player who drops below a ledge climbs back or dies as in OpenCE. Cost: resident code -1,459 B source, about 0.3 KB text, 0 data/RAM/VRAM/AICA. Reason it existed: tester report b8, contract 3 "walked off the short waterfall and could not climb back" (the climb problem comes back, her call) | src/level.c; docs/GAME_GUIDE.md | tests: outpost_recover test removed with the code; boot: OUTPOST contract 3 drop below the waterfall ledge, no banner, no teleport | no bake |
 
-| F-PVP-CHUPATHINGY | Optional Chupathingy native POC | PARTLY 2026-11-06. Recovered native movement, weapons, authority, reports and prediction onto Build 14 behind MP_CHUPATHINGY=1 plus session CROSSPLAY. Default 0; DCE v7 retained. Direct two-player Xbox Blood Gulch on-foot Slayer only; no map weapons/vehicles. Runtime match state allocated only for native play, capped at 96 KiB; actual target text/heap and hardware performance UNMEASURED, not accepted. Before LOADED require 2 MiB free main RAM and 448 KiB VRAM. No private assets, release/version credit or merge. Host/synthetic tests do not prove a rendered crossplay match. See docs/archive/multiplayer/CHUPATHINGY_SPIKE.md. | src/net/opence_*, src/level.c, src/menu.*, mk/mp.mk | POC branch | real-host/game/hardware gates open |
+| F-PVP-CHUPATHINGY | Optional Chupathingy native POC | PARTLY 2026-11-06. Recovered native movement, weapons, authority, reports and prediction onto Build 14 behind MP_CHUPATHINGY=1 plus session CROSSPLAY. Default 0; DCE v7 retained. Direct two-player Xbox Blood Gulch on-foot Slayer only; no map weapons/vehicles. Runtime match state allocated only for native play, capped at 96 KiB; actual target text/heap and hardware performance UNMEASURED, not accepted. Before LOADED require 2 MiB free main RAM and 448 KiB VRAM. No private assets, release/version credit or merge. Host/synthetic tests do not prove a rendered crossplay match. Update 2026-11-06: public catalog browsing AND native invite-route joining are REQUIRED target POC scope, neither implemented at inspected remote 270a13ba. Host CI 42224483692 passed; SH4 smoke 42224483761 compiled 19/20 selected objects but level.c lacks kos/mm.h with KOS 2.2.1 in both OFF/ON. Full link/boot remain OPEN. [Target design](../archive/multiplayer/CHUPATHINGY_TARGET_DESIGN.md); [handover](../archive/multiplayer/HANDOVER_CHUPATHINGY_20261106.md). Documentation-only update; runtime RAM/VRAM/AICA/text delta 0 B. No version/build credit. | src/net/opence_*, src/level.c, src/menu.*, mk/mp.mk | POC branch | real-host/game/hardware gates open |
````
