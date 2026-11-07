# Third-party notices: directory TLS and crypto

The multiplayer image links two libraries built from source. Their code is not copied into this repository. `tools/net/prepare_directory_tls.py` and `tools/net/prepare_directory_crypto.py` take them from the pinned OpenCE source tree (`899219cc`) at build time. The licence texts below are copied from that tree.

| Library | Used for | Licence, as its upstream states it | Text |
|---|---|---|---|
| Mbed TLS | TLS to the directory | Apache-2.0 OR GPL-2.0-or-later. Used here under Apache-2.0 | `third_party/licenses/mbedtls-LICENSE.txt` (its upstream `LICENSE`) |
| Monocypher | Signatures, and the crossplay tunnel when built with `MP_CHUPATHINGY=1` | BSD-2-Clause OR CC0-1.0 | `third_party/licenses/monocypher-LICENCE.md` (its upstream `LICENCE.md`) |

Any image or source package that ships these libraries carries these texts with it.

All third-party notices: `THIRD_PARTY_NOTICES.md` at the repository root; discs carry the texts in `LICENSES.TXT`.
