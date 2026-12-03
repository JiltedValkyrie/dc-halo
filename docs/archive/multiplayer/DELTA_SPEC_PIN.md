# Delta spec pin

Chupathingy's Delta spec is public and not copied here. Networking follows it (AGENTS: Chupathingy only; OpenCE stays truth for gameplay rules).

| What | Value |
|---|---|
| Repository | github.com/ChupathingyCE/chupathingyce |
| Lobby / Peer pin (the page layout we test against) | `93e5a61c7920863f4c1eec86854f3c5366bec63f` (2026-12-03): `docs/delta/peer.md`, `list.md`, `ports.md`, `versioning.md`, `console-https.md` |
| Older pin (the spike's citations) | `a693af691945cf3941dd8e7a7c2242e783e8fdbd` (2026-11-06): one page `docs/delta.md`; has no `lobby_ready`, HOST_RULES or `joins_locked` |
| Layout note | At the HEAD pin `docs/delta.md` is only an index; each old section's new place is in its table. Cite the new pages. |

## Where each lobby fact lives

- The lobby is the legacy game protocol over TCP, which Delta does not change (`peer.md` Lobby ready: "The countdown stays the game's"): packets 4 accepted, 6 settings, 7 countdown, 8 begin, 17 start request, 18 exit. Delta adds the advertisement tag (`peer.md` "The advertisement"), Delta Peer on UDP 5160 (HELLO, WELCOME, ROSTER, MAP, HOST_RULES, LOBBY_READY, LOBBY_STATE), and the list fields (`list.md`).
- Byte-level golden packets: `peer.md` "Examples". They are copied into `tests/delta_peer_ref.py` and checked by `tests/test_delta_lobby_flow.py`; the C client has no Delta Peer yet.
- Rejection reasons, countdown rules and the dedicated server's director live in Chupathingy's `port/linux/game/` source, not in these pages; that source is not cloned here (open: clone or read it with `gh` before re-sourcing the OpenCE-cited lobby code).

## Tests

`python -m unittest tests.test_delta_lobby_flow` replays a scripted host (fake sockets) through the real `opence_session.c` / `opence_transport.c`: advertisement tag, settings, countdown, begin, exit. One row per audit item (`KNOWN_GAPS` in the test names the open ones; each is an expected failure until fixed, then the decorator comes off).

Moving a pin: re-read the pages, re-copy the golden hex into `tests/delta_peer_ref.py`, run the test, change the commit above in the same change.
