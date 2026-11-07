# Third-party notices

Our code is MIT (`LICENSE`). Written by `tools/make_licenses.py --notices` from `third_party/licenses/manifest.json`; each disc carries the texts in `LICENSES.TXT`.

| Component | Used for | Licence | Text | Images |
|---|---|---|---|---|
| KallistiOS | Kernel and drivers, including the PPP addon | KOS License (BSD-3-Clause style) | `third_party/licenses/kos-LICENSE.KOS` | campaign, mp, crossplay |
| newlib | C library from the KOS toolchain | Per-file notices, collected in COPYING.NEWLIB | `third_party/licenses/newlib-COPYING.NEWLIB` | campaign, mp, crossplay |
| SH4ZAM | SH-4 math | MIT | `third_party/licenses/sh4zam-LICENSE` | campaign, mp, crossplay |
| SH4DOW-DC | Soft self-shadow | MIT | `third_party/sh4dow-dc/LICENSE` | campaign, mp, crossplay |
| SH4DER-CORE | Effect library | MIT | `third_party/sh4der-core/LICENSE` | campaign, mp, crossplay |
| Saira Semi Condensed | Menu font, converted at build time | SIL Open Font License 1.1 | `third_party/saira-semi-condensed/OFL.txt` | campaign, mp, crossplay |
| Mbed TLS | TLS to the directory | Apache-2.0 (upstream offers Apache-2.0 OR GPL-2.0-or-later; used under Apache-2.0) | `third_party/licenses/mbedtls-LICENSE.txt` | mp, crossplay |
| Monocypher | Signatures, and the crossplay tunnel | BSD-2-Clause (upstream offers BSD-2-Clause OR CC0-1.0) | `third_party/licenses/monocypher-LICENCE.md` | mp, crossplay |
| KCP | Crossplay tunnel | MIT | `third_party/kcp/LICENSE` | crossplay |
| GNU General Public License v3 | Crossplay tunnel code, derived from ChupathingyCE | GPL-3.0-or-later | `third_party/licenses/GPL-3.0.txt` | crossplay |
| GNU Affero General Public License v3 | Crossplay code modelled on OpenCE. A crossplay image is AGPL-3.0 as a whole | AGPL-3.0-or-later | `third_party/licenses/AGPL-3.0.txt` | crossplay |

Crossplay images (`MP_CHUPATHINGY=1`) are AGPL-3.0-or-later as a whole and carry `SOURCE.TXT`. Default images link none of that code.

The browser tool's core is GPL: see `tools/browser-test/core-patches/NOTICE.md`.
