# Native crossplay: target design

**Decision date:** 2026-11-06
**Owner requirement:** Public catalog integration is part of the target POC, not an optional follow-up.
**Implementation baseline:** `lamb2k/dc-halo`, `feature/chupathingy-crossplay-spike`, `270a13ba3c50980cbd92b65a89a7a07ca247546c`.

This document defines the target. It does **not** say the public catalog or its invite transport is implemented. The baseline has an opt-in, direct-address native gameplay integration and host tests, but no verified bootable crossplay image. Read the [handover](HANDOVER_CHUPATHINGY_20261106.md) for evidence and execution order. The only status tracker remains `docs/plans/FEATURE_GAPS.md`, F-PVP-CHUPATHINGY.

## 1. User experience and completion bar

With **PC CROSSPLAY OFF**, FIND MATCH, direct joining, DCE v7, the signed DCE directory, its relay, modes, bots, vehicles and current limits retain their existing behavior.

With **PC CROSSPLAY ON**, FIND MATCH > JOIN opens a **live public crossplay catalog in the existing server-browser screen**. It shows real games, map, game type, occupancy, announced protocol version, and a meaningful availability reason. REFRESH and DIRECT CONNECT remain available. Selecting an eligible listed game resolves its native invite/route, joins the host and reaches the same native gameplay path used by direct-connect testing.

**A populated list alone is not the completed catalog feature.** A compatible, owner-approved public listing must be selectable through to a real match. An invite-only row remains disabled until its actual transport is implemented. Do not manufacture an IP address, offer a nonfunctional JOIN button, or imply all public games are supported.

Direct-IP is a diagnostic fallback and an early test gate, not the final crossplay discovery experience. Keep a native Dreamcast renderer and simulation; no required PC simulation companion and no replacement of working DCE netplay.

## 2. One game implementation, separate discovery and transport

| Layer | Reuse / target responsibility |
|---|---|
| Mode selection | Existing CROSSPLAY control; latch backend, version and capability profile for the connection/match. No mid-match switch or silent downgrade. |
| Browser presentation | Existing `PAGE_MP_BROWSER`, `menu_directory_*` hooks and list/card layout. Stable row identity across refreshes. |
| DCE provider | Existing signed directory and DCE relay, unchanged when CROSSPLAY is OFF. |
| Public native provider | New bounded reader of Chupathingy's machine-readable public catalog; no DCE enrollment/signing identity sent to it. |
| Normalized record | Source, full invite/session identity, metadata, announced version, age, route kind and compatibility reason. A listing is discovery data, not a gameplay ticket. |
| Native route | Explicit direct TCP/UDP route, or an audited native invite/tunnel route. Both feed the existing native session adapter. |
| Admission / content | `opence_transport`, `opence_session`, `opence_content` and real loader gates. Fresh advertisement/settings/content checks after selection. |
| Gameplay | Existing `opence_lobby`, world/object bindings, native ticks, prediction, weapons, authority and reports. Keep one owner for each lifecycle and simulation state. |

`chupathingy_flow` and the admission tools are host-side POC components. Do not accidentally install a second lifecycle or replace the integrated `opence_lobby` path just because those helpers exist. Reuse or consolidate only after identifying the actual runtime call graph.

## 3. Public catalog contract

### Required source

The inspected public endpoint is:

```text
https://stats.chupathingy.org/v1/games.txt?fields=24&coop=1
```

The contract was inspected at Chupathingy `a693af691945cf3941dd8e7a7c2242e783e8fdbd`, `port/linux/src/browser.c` and `docs/delta.md`. Fetch the machine-readable feed, not the website's rendered HTML. The feed contains Chupathingy and some OpenCE listings; it is not evidence that every implementation or session is included.

The inspected format is tab-separated, one game per line. Field numbers below are **one-based**:

| Fields | Meaning |
|---|---|
| 1–8 | Invite, name, map, engine, players, maximum players, open, network version |
| 9–12 | Age, score limit, teams, roster |
| 13–17 | Region, platform, hosting category, protocol family, machine summary |
| 18–24 | Game-type text, capabilities, map title, map pack, map tag, playlist, OpenCE dedicated-server label |

The inspected invite length is 64 characters. Confirm its encoding against the pinned invite implementation before accepting it for resolution. Do not put a truncated invite in the DCE directory's 17-byte ID and use it as a unique session key. Older replies may omit optional trailing fields. Unknown or absent metadata stays unknown; it must not create capabilities or a direct route.

Revalidate the schema using an actual feed before claiming live integration. This handover session could not retrieve that endpoint from its execution environment; that is **not** evidence that the service is down. No live public response or public-session join was verified here.

### Normalization and selection

Keep full source identity and invite, display-safe strings, numeric fields with explicit bounds, and separate route/compatibility state. Deduplicate by the full authenticated/resolved identity where available, otherwise by full provider/invite identity; never name or map alone. Do not merge unrelated sessions because their labels match.

Expose distinct outcomes: version unsupported, map unsupported, mode/rules unsupported, capacity too large, full, closed, stale, dedicated-host profile unqualified, invite transport unavailable, and candidate for admission. A candidate is not a verified-compatible game. Retain the latest selection by identity plus view generation; re-resolve it if refresh removes or changes the row.

Keep unsupported public games visible with reasons, subject to the bounded view. Label a partial view as partial. An empty compatible subset is different from an empty catalog, a malformed response, a failed HTTPS request and an unavailable provider.

### Runtime fetching

Reuse the existing worker/poll lifecycle and HTTPS primitives where they fit. No DNS, blocking TLS, VMU I/O or parsing on the game/render thread. The worker publishes a completed generation; menu state is owned by the menu thread. Cancellation drains the worker before freeing storage or closing the shared link. No refresh or catalog worker during a native match.

Initial **proposed** limits, to qualify against the real feed and target memory: 16 visible rows, a 4 KiB streaming line buffer, a 64 KiB response budget, at most 256 scanned rows, a five-second refresh throttle and a 90-second local freshness limit. These are design limits, not measured costs or upstream guarantees. Discard/diagnose an oversized row without retaining arbitrary text; reject an oversized/truncated document rather than presenting a fabricated complete list. Prefer streaming and early field skipping to copying large rosters that the UI does not use. Revise these limits from captured fixtures rather than silently clipping valid data.

The signed DCE response limit is currently 16 KiB. Do not enlarge its global buffer or weaken its framing/authentication merely to accommodate the public provider. Keep public-provider buffering and policy separately bounded. Avoid another permanent thread or static full-response buffer.

## 4. Trust, privacy and connectivity

The public catalog is authenticated by **HTTPS certificate-chain and hostname verification**. This is not the DCE directory's Ed25519-signed response contract. Introduce an explicit, narrowly scoped public-GET policy; never globally permit unsigned DCE replies or reuse enrollment's relaxed-clock behavior. Existing DCE signatures, expiry and join-ticket checks remain intact.

Use a properly provisioned CA trust anchor and trustworthy time. The console also needs real entropy for TLS, even for anonymous browsing. Reuse local entropy provisioning, but do not require a DCE server account merely to browse a public catalog. Never send the VMU private seed, DCE signing key, enrollment token, profile key or unrelated credentials. Missing CA, entropy and time need distinct, actionable failures. No insecure-TLS fallback.

The catalog URL is fixed or deliberately configured. A row cannot supply a URL to fetch, executable code, a command, a certificate exception or a map-download destination. Bound and sanitize displayed names. Redact tokens, private keys and raw invite payloads in diagnostics; keep enough source/version/route information to debug.

**Catalog lookup and invite transport are different components.** A 64-character invite is not an IPv4 address. Implement its native key/token resolution, signaling, endpoint verification and transport framing from an audited pinned contract. Route identity must remain bound to the selected game. Reject unsupported route types rather than silently attempting unrelated endpoints. Do not contact arbitrary loopback, metadata-service, broadcast or multicast addresses supplied by untrusted catalog text.

Never send OpenCE/Chupathingy traffic through a DCE v7 relay allocation. Do not treat a tunnel's UDP port as the host's native TCP/UDP port. Public NAT traversal and relay fallback require their own proof, including cancellation and teardown. A metadata proxy is an optional future implementation choice—not a required PC game-simulation process and not authorized for deployment by this document.

## 5. Compatibility is protocol-based, not brand-based

| Host / implementation | Current evidence and target policy |
|---|---|
| Chupathingy player-host using the audited v41 contract | First native gameplay candidate; real paired play remains unverified. Confirm the actual advertisement, not a release label. |
| OpenCE v41 player-host | Candidate under the same complete content, settings, slot and transport contract; qualify independently. |
| Version 32 | Host-side admission layouts exist. Current integrated gameplay remains v41-only. Admission success must not unlock v32 play. |
| Vita / another fork | Eligible only when its **hosting** version and behavior match a qualified profile. The inspected Vita can join v41 while hosting crossplay as v32; client support is not host support. |
| Native dedicated servers | Outside the initial two-machine player-host profile. Add explicit machine/roster/authority qualification before enabling those rows. |
| Retail Halo PC / Custom Edition, MCC, retail Xbox system-link | Not implicitly supported by the shared OpenCE adapter. Distinct protocols and map formats require their own implementation. |

Initial playable scope remains two advertised player slots, one PC player-host and one Dreamcast client, Xbox Blood Gulch, audited on-foot Slayer settings, AR/pistol starts, no map weapons or vehicles. Keep full source-content provenance and loader checks. Do not disable validation to populate the joinable list.

Many real public servers may fall outside this scope. Public discovery should still show them truthfully. Use an existing compatible listed host, or an explicitly owner-approved controlled listed host, for end-to-end qualification. Do not auto-publish or reconfigure a public server as a side effect of browsing.

Chupathingy may change its announced legacy version through its own compatibility tables. DCE must use its own audited per-version capability matrix and latch the chosen profile for the session. Do not copy a broad upstream version range into DCE or relabel unsupported hosts as v41.

## 6. Memory, defaults and non-regression

`MP_CHUPATHINGY=0` remains the release default. Building the feature ON requires the existing native build flags; the runtime CROSSPLAY choice remains required. Runtime OFF must not start a public request, allocate catalog state, enroll a device or create a native session. Compiling the feature ON can increase linked text even while runtime OFF; measure it honestly.

The existing native match-state **ceiling** is 96 KiB, not its measured usage. The native load checks require at least 2 MiB free main RAM and 448 KiB free VRAM. Catalog storage must drain/release before loading the match and must not spend those reserves. A public browser must add no texture or audio assets; expected incremental VRAM/AICA is zero, subject to target verification. Report actual text, BSS, heap, worker stack, TLS peak and frame cost before acceptance. No permanent-memory increase is accepted without the project's required budget offset/review.

Preserve DCE player limits and its modem behavior. Do not infer native TCP/UDP modem support from successful DCE DreamPi tests. Native BBA/Flycast, real BBA hardware, WAN invite routes and modem are separate qualifications.

## 7. Required delivery gates

| Gate | Evidence required |
|---|---|
| A. Target build | Correct project SDK; OFF and ON compile; linked SH ELF passes the existing checker; real footprint recorded. |
| B. Catalog parser and provider | Versioned/older/extended TSV fixtures, malformed/overflow/duplicate/oversized inputs, TLS failures, cancellation, refresh throttling and freshness tests. Signed DCE tests remain unchanged. |
| C. In-game catalog | CROSSPLAY ON shows real public rows in Flycast; OFF makes zero public requests; errors and disabled reasons are accurate; selection stays bound to the row identity. |
| D. Listed-game route | A compatible public row resolves through its actual invite route. No invented address or DCE relay reuse. Wrong-peer, stale-invite, timeout and cancellation tests pass. |
| E. Real match | Listed-game join reaches actual loading/object synchronization, bidirectional movement and combat, death/respawn, matching score and clean end/leave/rejoin. No fabricated READY/LOADED. |
| F. Dreamcast and release | Real BBA run, sustained budgets/cleanup, ordinary DCE regression, required reviews and explicit merge approval. Full ten-shard tests before image/merge. |

A direct-address match can establish the gameplay portion of E early, but it does not satisfy D. Catalog implementation may proceed in parallel with the SDK/build fix. Do not park it as optional once direct-IP testing works.

## References

- [Baseline source](https://github.com/lamb2k/dc-halo/tree/270a13ba3c50980cbd92b65a89a7a07ca247546c), especially `src/net/directory_*`, `src/net/opence_*`, `src/menu.c`, `src/menu_draw.c` and `mk/mp.mk`.
- [Pinned public catalog contract](https://github.com/ChupathingyCE/chupathingyce/blob/a693af691945cf3941dd8e7a7c2242e783e8fdbd/port/linux/src/browser.c), `parse_game` and `update_list`; [Delta List and version announcements](https://github.com/ChupathingyCE/chupathingyce/blob/a693af691945cf3941dd8e7a7c2242e783e8fdbd/docs/delta.md).
- [Pinned Vita per-game wire reference](https://github.com/BirchWoodGod/halo-ce-vita/blob/cbcdbe8c76430cfb61eb4fbf0e465f01d7503d28/port/linux/include/network_wire.h).
- Existing native behavior contract: OpenCE `899219cc0a14b03bc12f0517a1e9ee4c37158af8`, cited in the adapter source.

These references describe protocol facts and behavior, not permission to copy implementation code. Review source licenses before reuse. No upstream implementation is imported by this documentation change.
