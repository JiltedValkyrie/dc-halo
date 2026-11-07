# Multiplayer roadmap

What's next after Build 13, with no dates. FEATURE_GAPS.md stays the detailed tracker.

## Build 14

| Item | State |
|---|---|
| Ghost and Scorpion in matches: all 8 Blood Gulch vehicles by default in Warthog-only game types | Built and merged with Build 13, works in Flycast, Blood Gulch needs a rebake |
| All 16 maps online, including Halo 2's Midship, Lockout and Ivory Tower | Built, each loads and plays a short paired match in Flycast |
| Capture the Flag and Oddball online | Built, works in Flycast on Blood Gulch, needs a server update |
| King of the Hill, Crazy King and Race online | Built, works in Flycast |
| Rejoin after a drop, and late join | Built, works in Flycast and host tests |
| Rematch without leaving the lobby | Built, reloads and plays in Flycast |
| Guests hear full death cries and bot voices | Built, Flycast only |
| Crosshair names on guests, and bot camouflage seen by other humans | Names built, Flycast only; camouflage not rechecked |
| A clearer message when a corrupt disc connects | In progress |
| KOS: hold a closing packet that arrives ahead of missing data | In progress |
| Guest Warthog gun fired by the AI: host keeps the seated guest's human flag | Built, needs a console run |
| Black frames at a guest's first spawn and in a forced seat | Built, Flycast only |
| Missing textures: a lost disc read retries, and test images show the count | Built, cause of the console report unproven |

**Also due in Build 14**

- Blood Gulch rebaked with its fixes; softer vehicle textures need no bake. Flycast only
- Build 15: bright sky patch fixed on the clear afternoon match maps (F-MP-SKY-DOME). Flycast only
- Modem ceiling test, then choose 10 or 7.5 updates a second
- Find the cause of modem packet loss: under 1% on an earlier run, 3% in this session. So far: only console to relay, never relay to host; most lost packets still reach the DreamPi as good frames. Leading suspect DreamPi WiFi send, not game code. Proof owed: pi_hops.sh in one console session
- Run all of it on a real console

**Later**

- Rematch room: change map or rules between rounds. Built, works in Flycast, look approved.
- KOS TCP FIN patch upstream, only after a console proves it (user 2026-11-06).
- Vehicles-off option online, so a modem match can have 4 players in King, Crazy King and Race. Built, works in Flycast, needs a real modem run.

## Build 15

- King, Crazy King, Race, CTF and Oddball on Midship, Lockout and Ivory Tower. Build 14 offers Slayer and Team Slayer there. Hill markers likely exist in Halo 2's own map data: tools/assets/export_netgame_h2.py drops types 0-4 and 10-14. Unverified. Race has no known source (type 6 is a hypothesis).
- Crossplay: integrate fork branch feature/chupathingy-crossplay-spike 5b62228c (docs/archive/multiplayer/HANDOVER_CHUPATHINGY_20261106.md, CHUPATHINGY_TARGET_DESIGN.md). Browsing the public catalog and joining a compatible listed game are required, not optional. F-PVP-CHUPATHINGY stays PARTLY.
- Rare load hang (F-MP-DMA-STUCK): known issue in Build 14.
- Build 15: bright sky patch fixed on the clear afternoon match maps (F-MP-SKY-DOME). Flycast only
- Modem packet loss work.

## Proof still to collect

- 3 or more humans, with real consoles
- Console against console, and a console as host, including its spare CPU
- A player outside the host's network, through the relay
- Lines slower than 33,600
- Other maps on a console
- 15 minute matches, and several in a row

## On hold or not planned

- **Not planned:** host migration, which is expensive. Vehicle respawn, which the Xbox game doesn't have.
