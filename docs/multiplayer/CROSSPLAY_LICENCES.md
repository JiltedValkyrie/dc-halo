# Crossplay licence list

Working list for the owner's licence decision. It is an engineering record, not legal advice. Nothing here changes the repository's licence or removes a notice.

## Upstream licences, as read

| Project | Revision read | Licence, from its own files |
|---|---|---|
| This repository | Build 15 branch | MIT (`LICENSE`), with third-party code under its own terms (README) |
| OpenCE | `899219cc0a14b03bc12f0517a1e9ee4c37158af8` | AGPL-3.0-or-later (`LICENSE`, README licence section). **Not plain GPL.** Its README says hosting for others carries a duty to offer source |
| ChupathingyCE | `396e6958dc8cba4b38318781b9cab9b2027dc533` | GPL-3.0-or-later (`LICENSE`, README badge) |
| Halo 64 Link | Not read | Unknown. No checkout was opened for this list, and no file here is known to come from it. Check it before any Halo 64 work |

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
| `tools/net/chupathingy_*`, `tools/net/*_chupathingy_*`, `tests/test_chupathingy_*`, `tests/test_opence_*` | Spike tooling and tests | Line overlap: generic lines only | Same as the row above |
| `src/net/opence_stock_maps.inc`, `tools/net/opence_map_audit.py`, `tests/test_opence_stock_maps.py`, `tests/opence_lobby_map_test.c`, stock map and map-weapon code in `src/net/opence_content.c`, `opence_lobby.c`, `opence_weapons.c`, `opence_level_authority.inc` | Written for this repo. OpenCE read: `game_engine.h` options, `game_engine.c` variant builders and item spawns, `network_damage.c` static targets, `network_objects.c` pickups, `server_gametypes.c` keys. The table holds SHA-256 values and tag paths of the stock maps, no map bytes | Written in this lane | Same as the first row (owner has accepted GPL/AGPL terms) |
| Directory TLS and crypto (`tools/net/prepare_directory_tls.py`, `prepare_directory_crypto.py`) | Build Mbed TLS and Monocypher from the OpenCE source tree at build time. Already in Build 14, not new to crossplay | Script names and build rules read; licences of the two libraries not yet read | Confirm each library's notice ships with any image |
| Invite tunnel, not written yet | Must interoperate with ChupathingyCE `port/linux/src/p2p.c`, `p2p_signal.c`, `p2p_crypto.c` and the OpenCE versions. Those sources have been read, so any port is **derived from GPL-3.0 and AGPL-3.0 code** | Read in part | **Owner decision 2** |
| KCP (`port/third_party/kcp` upstream) | Third-party library the tunnel uses | Not yet read | Read its licence before import |

## Owner decisions

1. **Repo licence and OpenCE.** The README says the engine follows the OpenCE decompilation, while the repo is MIT and OpenCE is AGPL-3.0-or-later. This predates crossplay, but native crossplay follows OpenCE much more closely. Decide whether these files, or the crossplay build, carry AGPL terms.
2. **Tunnel code.** Public games are reached through an invite tunnel, so public play needs this code. Writing it from these sources should be treated as a GPL-3.0/AGPL-3.0 derivative. A crossplay image would then need those licence files, notices and a source offer. Keeping `MP_CHUPATHINGY=0` as the default keeps the tunnel out of ordinary builds' objects, but the source would still be in the repo.
3. **AGPL network clause.** If any crossplay service is deployed from AGPL-derived code, its users may have to be offered the source. No such service exists today.
