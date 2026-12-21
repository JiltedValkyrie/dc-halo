# Crossplay and third-party licences

This repository is licensed under **AGPL-3.0-or-later** ([LICENSE](../LICENSE)). This document lists the upstream projects and third-party libraries used by the crossplay and networking components. It is an engineering record, not legal advice.

## Upstream licences

| Project | Revision read | Licence |
|---|---|---|
| OpenCE | `899219cc0a14b03bc12f0517a1e9ee4c37158af8` | AGPL-3.0-or-later (`LICENSE`). Running a hosted service for others requires offering the source. |
| ChupathingyCE | `396e6958dc8cba4b38318781b9cab9b2027dc533` | GPL-3.0-or-later (`LICENSE`). Compatible with AGPL-3.0-or-later under section 13. |
| ChupathingyCE tunnel sources | `a693af691945cf3941dd8e7a7c2242e783e8fdbd` | GPL-3.0-or-later (`p2p.c`, `p2p_signal.c`, `p2p_crypto.c`). |
| Halo 64 Link | `d41b77630946ffa4ed88c5ae454d083ed626c69c` | GPL-3.0-or-later (`LICENSE`). Reference only; no code taken. |
| KCP (`port/third_party/kcp`) | With ChupathingyCE `a693af69` | MIT, Copyright (c) 2017 Lin Wei (`LICENSE`). |
| Monocypher 4.0.3 (`port/third_party/monocypher`) | With ChupathingyCE `a693af69` | BSD-2-Clause OR CC0-1.0. |
| Halo 64 (`halo-64`) | Depth-1 clone, 2026-11-06 | CC0 1.0 (`LICENSE.md`). Reference only; no code taken. |

## Components

| Files | Origin | Licence / notice |
|---|---|---|
| `src/net/opence_*`, `src/net/chupathingy_flow.*`, `src/net/opence_stock_maps.inc`, `src/level.c` / `src/weapon.c` crossplay blocks | Modelled on OpenCE behaviour and wire format | AGPL-3.0-or-later (`SPDX-License-Identifier` in `src/net/` headers/sources) |
| `src/net/xp_tunnel.*`, `src/net/xp_route*`, `tests/xp_tunnel_test.c`, `tests/xp_live.c` | Follows wire format and key derivation of ChupathingyCE `a693af69` | GPL-3.0-or-later (`SPDX-License-Identifier` in files) |
| `third_party/kcp/` | KCP copied from ChupathingyCE `a693af69` with local RTO clamp and `offsetof` edit | MIT (`third_party/kcp/LICENSE`) |
| `src/net/crossplay_catalog.*`, `tests/crossplay_catalog_test.c`, `tests/test_crossplay_catalog.py` | Original implementation; field layout references ChupathingyCE `browser.c` `parse_game` | AGPL-3.0-or-later |
| `src/net/crossplay_http.*`, `crossplay_fetch.*`, `crossplay_provider*`, `crossplay_limits.*` | Original implementation using existing Mbed TLS profile and `directory_fetch.c` | AGPL-3.0-or-later |
| `tools/net/crossplay_roots/isrg-root-x2.pem` | Let's Encrypt ISRG Root X2 public certificate (pinned by SHA-256) | Public data |
| `tools/net/prepare_directory_tls.py`, `prepare_directory_crypto.py` | Build Mbed TLS (Apache-2.0 OR GPL-2.0-or-later) and Monocypher (BSD-2-Clause OR CC0-1.0) | Texts in `third_party/licenses/`; listed in `tools/net/THIRD_PARTY_NOTICES.md` |
| `tools/browser-test/core-patches/` | Patches to Flycast with EmulatorJS/RetroArch frontend notes (not part of game images) | GPL-2.0-or-later / GPL-3.0 (`https://github.com/lamb2k/dce-web-tool`, commit `fccb44a`) |
| `tools/browser-test/gateway/` | Links libslirp v4.9.1 (pinned in `dependencies.json`) | BSD-3-Clause |
| Directory server | Standalone repository | AGPL-3.0 (`https://github.com/lamb2k/dce-directory-server`) |
| Official crossplay server | OpenCE with local patch | AGPL-3.0-or-later (`https://github.com/lamb2k/opence-dce-server`, commit `0800fdf2c35fdbcb3a177d7142f7decbc70544df`) |

## Requirements for distribution

- **Combined builds:** distributed under **AGPL-3.0-or-later**, keeping all upstream copyright and licence notices.
- **Hosted services:** AGPL-3.0 requires offering corresponding source to users of any hosted server derived from this code.
- **Disc images:** third-party licence texts (Mbed TLS, Monocypher, KCP, GPL-3.0, AGPL-3.0) and a source offer should be included in `LICENSES.TXT` when packaging images.
