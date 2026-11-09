# Crossplay licence list

Working list for the owner's licence decision. It is an engineering record, not legal advice. Nothing here changes the repository's licence or removes a notice.

## Upstream licences, as read

| Project | Revision read | Licence, from its own files |
|---|---|---|
| This repository | Build 15 branch | MIT (`LICENSE`), with third-party code under its own terms (README) |
| OpenCE | `899219cc0a14b03bc12f0517a1e9ee4c37158af8` | AGPL-3.0-or-later (`LICENSE`, README licence section). **Not plain GPL.** Its README says hosting for others carries a duty to offer source |
| ChupathingyCE | `396e6958dc8cba4b38318781b9cab9b2027dc533` | GPL-3.0-or-later (`LICENSE`, README badge) |
| ChupathingyCE tunnel sources | `a693af691945cf3941dd8e7a7c2242e783e8fdbd` | GPL-3.0-or-later. `p2p.c`, `p2p_signal.c`, `p2p_crypto.c` unchanged from `396e6958` |
| Halo 64 Link | `d41b77630946ffa4ed88c5ae454d083ed626c69c` | GPL-3.0-or-later (`LICENSE`, `link/README.md`). Read as a reference; no code taken |
| KCP (`port/third_party/kcp`) | With ChupathingyCE `a693af69` | MIT, Copyright (c) 2017 Lin Wei (`LICENSE`) |
| Monocypher 4.0.3 (`port/third_party/monocypher`) | With ChupathingyCE `a693af69` | BSD-2-Clause OR CC0-1.0 |
| Halo 64 (`halo-64`) | Depth-1 clone, 2026-11-06 | CC0 1.0 (`LICENSE.md`). No file here comes from it |

## How the check was done

For the 77 text files changed from Build 14 `fc96257e` to spike `5b62228c`, each added line was normalised for whitespace and compared with every line in the OpenCE and ChupathingyCE trees. Lines under 24 characters and preprocessor lines were left out.

**What it shows:** the only matches are small: 8 to 9 lines at most per file. By file type:

- Python tools and tests: generic lines such as imports and `argparse` calls.
- `tests/opence_authority_test.c`: 1 line.
- Other added C and header files under `src/`: 0 lines.

**What it does not show:** that those files are independent. A file can be translated from upstream and share no exact line. The spike's own text says it follows OpenCE behaviour and wire layouts.

Files were not read one by one against upstream for this first pass.

## Files

| Files | Origin | Checked by | Needs |
|---|---|---|---|
| `src/net/opence_*`, `src/net/chupathingy_flow.*`, `src/level.c` POC blocks, `src/weapon.c` POC blocks | Written for this repo, modelled on OpenCE behaviour and wire format, and cited in comments. Treat as possibly derived from OpenCE | Line overlap: 0 in `src/` | **Owner decision 1** |
| `src/net/crossplay_catalog.*`, `tests/crossplay_catalog_test.c`, `tests/test_crossplay_catalog.py` | Written new for Build 15. The author read ChupathingyCE `port/linux/src/browser.c` `parse_game` for field order and meaning. Structure differs (byte stream, no line buffer, stricter numbers). All test rows are synthetic | Written in this lane | Field layout is an interface fact. Credit ChupathingyCE as the reference |
| `src/net/crossplay_http.*`, `crossplay_fetch.*`, `crossplay_provider*`, `crossplay_limits.*`, `tests/crossplay_provider_test.c`, `tests/crossplay_fetch_host.c`, `tests/test_crossplay_public.py` | Written new for Build 15. Uses the existing Mbed TLS profile; socket handling follows this repo's `directory_fetch.c` | Written in this lane | None new |
| `tools/net/crossplay_roots/isrg-root-x2.pem`, `tests/fixtures/crossplay_games_f24.txt` | ISRG Root X2 public certificate, as published by Let's Encrypt. Fixture: a captured public list with names, rosters and invites replaced | Certificate pinned by SHA-256 | Public data, no secret |
| `tools/net/chupathingy_*`, `tools/net/*_chupathingy_*`, `tests/test_chupathingy_*`, `tests/test_opence_*` | Spike tooling and tests | Line overlap: generic lines only | Same as the row above |
| `src/net/opence_stock_maps.inc`, `tools/net/opence_map_audit.py`, `tests/test_opence_stock_maps.py`, `tests/opence_lobby_map_test.c`, stock map and map-weapon code in `src/net/opence_content.c`, `opence_lobby.c`, `opence_weapons.c`, `opence_level_authority.inc` | Written for this repo. OpenCE read: `game_engine.h` options, `game_engine.c` variant builders and item spawns, `network_damage.c` static targets, `network_objects.c` pickups, `server_gametypes.c` keys. The table holds SHA-256 values and tag paths of the stock maps, no map bytes | Written in this lane | Same as the first row (owner has accepted GPL/AGPL terms) |
| Directory TLS and crypto (`tools/net/prepare_directory_tls.py`, `prepare_directory_crypto.py`) | Build Mbed TLS and Monocypher from the OpenCE source tree at build time. Already in Build 14, in **every** multiplayer image, not only crossplay | Licences read from the pinned tree: Mbed TLS Apache-2.0 OR GPL-2.0-or-later, Monocypher BSD-2-Clause OR CC0-1.0. Texts in `third_party/licenses/`, listed in `tools/net/THIRD_PARTY_NOTICES.md` | **Open:** the notices are in the repository but no image carries them yet, see "What Build 15 ships" |
| Browser core patches (`tools/browser-test/core-patches/`) | GPL-2.0-or-later patches to Flycast, with GPL-3.0 EmulatorJS/RetroArch frontend notes. Not part of a game image | `LICENSE`, `LICENSE-GPL-2.0.txt`, `LICENSE-EJS-GPL-3.0.txt`, `NOTICE.md` in the folder | The web tool serves a GPL binary core built from these: its corresponding source must stay available to visitors. Since 2026-11-07 (#62) the live core is built without the prebuilt `flycast_stubs.o`, from source published at https://github.com/lamb2k/dce-web-tool (`fccb44a`), linked from the site's "Source and licences" page |
| Gateway helper (`tools/browser-test/gateway/`) | Links libslirp v4.9.1, BSD-3-Clause, pinned in `dependencies.json` | Pin read | Keep its notice with any shipped helper |
| Directory server | AGPL-3.0, moved out of this repository, see below | `LICENSE` in its own repository | Published: https://github.com/lamb2k/dce-directory-server |
| `src/net/xp_tunnel.*`, `src/net/xp_route*`, `tests/xp_tunnel_test.c`, `tests/xp_live.c` | Written new for this repo, following the wire format and key derivation of ChupathingyCE `port/linux/src/p2p.c`, `p2p_signal.c`, `p2p_crypto.c` at `a693af69`. Treated as **derived from GPL-3.0-or-later** code | Written in this lane; those sources were read | Accepted below |
| `third_party/kcp/` | KCP copied from ChupathingyCE `a693af69` with two local edits: `ikcp.c` clamps the measured round trip to `IKCP_RTO_MAX` (a peer sets the echoed time, which could overflow the arithmetic), and `ikcp.h` uses `offsetof` in `IOFFSETOF` | MIT notice kept in `third_party/kcp/LICENSE` | Keep the notice |
| KCP (`port/third_party/kcp` upstream) | Third-party library the tunnel uses | Licence read: MIT | Keep its notice with the source and any image |

## Owner decision (2026-11-06)

The owner accepted the GPL and AGPL terms: "I'm good with all. terms".

- **Tunnel:** treat it as derived work of GPL-3.0 and AGPL-3.0 code.
- **Crossplay builds:** carry those licence files and notices, plus a source offer.
- **Build flag:** crossplay stays `MP_CHUPATHINGY`, off by default.
- **Official server:** runs OpenCE with a small patch of ours, and its exact source is public, as the AGPL asks of a hosted service: https://github.com/lamb2k/opence-dce-server, commit `0800fdf2c35fdbcb3a177d7142f7decbc70544df`. Its server notice links to that commit. Any new server patch is published there before it runs.
- **Repo licence:** the other code is not relicensed. The README's MIT statement and OpenCE's AGPL terms remain side by side, as they did before crossplay.
- **Hosting for others:** AGPL requires offering the source to users of any service we host from AGPL-derived code. Publish that source when deploying one.
- **Open (#72):** no repository tool writes `LICENSES.TXT` yet, so no disc built from this tree carries these texts or the source offer (the Release 1 stage had a hand-added copy). Lead ruling 2026-11-07 on #72 holds the plan.
- **Image contents:** licence files include the KCP and Monocypher notices, and derived files keep upstream copyright notices.

## What Build 15 ships, checked 2026-11-07

Default Build 15 images build with `MP_CHUPATHINGY=0`, so the crossplay code is not linked, and the owner's terms for crossplay builds do not reach them.

| Item | In default image | In `MP_CHUPATHINGY=1` image | Covered above |
|---|---|---|---|
| Game code | Yes, MIT | Yes | Yes |
| Mbed TLS, Monocypher | Yes | Yes | Yes |
| `src/net/opence_*`, `chupathingy_*` | Compiled out or not linked | Yes | Yes, decision 2026-11-06 |
| `src/net/xp_tunnel.*`, `xp_route*`, KCP | No | Yes | Yes, decision 2026-11-06 |
| `src/net/crossplay_*`, ISRG Root X2 | No | Yes | Yes |

## Conflicts with the MIT root: where they stand

This is an engineering reading, not legal advice.

1. **Derived source under an MIT root: lines added.** With the owner's approval, the 42 `src/net/opence_*`, `chupathingy_*` and `xp_*` files, plus `tests/xp_tunnel_test.c`, `tests/xp_live.c` and `tests/opence_lobby_map_test.c`, carry a `SPDX-License-Identifier` line: AGPL-3.0-or-later for the OpenCE-modelled files, GPL-3.0-or-later for the tunnel. The README names these paths. `src/level.c` and `src/weapon.c` POC blocks, and the spike tools and tests, have no line. The root `LICENSE` is unchanged, and it is the upstream maintainer's as well as ours.
2. **Crossplay image licence.** A binary linking those files goes out under GPL-3.0/AGPL-3.0 terms as a whole, with source offered. Mbed TLS under Apache-2.0, Monocypher and KCP are read as compatible. No disc built from this tree carries `LICENSES.TXT` yet (#72, open): the Mbed TLS, Monocypher and KCP texts, the GPL-3.0 and AGPL-3.0 texts and a source offer naming the commit: no build step writes them.
3. **Notices in default images.** Mbed TLS (Apache-2.0) asks that its licence text go with distributions, in binary form too. Multiplayer images have shipped without it since Build 14. No repository tool writes `LICENSES.TXT` for any image yet (#72, open).
4. **Directory server.** It is AGPL-3.0 and now lives at https://github.com/lamb2k/dce-directory-server.
