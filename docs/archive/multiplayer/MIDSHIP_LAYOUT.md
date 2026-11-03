# Midship (Halo 2) Slayer layout for hand placement (Scholar, 2026-11-02)

**SUPERSEDED 2026-11-03:** the Halo 2 scnr netgame equipment block is decoded (21 rows, 48 Slayer starts, spawn time s16 at +0x0E in seconds: sword 15 s). The decode wins wherever this table differs: no SMG rows (SMG is the start weapon), no Brute Shot on vanilla Midship, every respawn second below is HYPOTHESIS. Keep for callouts and the CE swap column only.

From memory of Halo 2 (2004) default Slayer on Midship + MLG callouts. The H2 netgame equipment block in our data is not decoded; when it is, THAT beats this file (Halo 2 address rule: log the decode in the dce-notes clone same day). Confidence per row.

Map frame: symmetric Covenant cruiser hold. Two bases on opposite ends, each a two-floor block: PINK base ("P1 bottom, P2 mid, P3 top" callouts) and the opposite base (BLUE / "Blue side", same floors). Between them: TOP MID (raised centre platform with the SWORD), BOTTOM MID / STREET (floor under it), two side lanes: CARBINE SIDE (open ledges, "Carbine 1 / Carbine 2") and RAMP SIDE (open ramp / closed ramp). Ring walkway round the outer wall at mid height.

| spot (callout) | H2 item | count | CE swap (per MP_DISC3_MAP_PICKS) | respawn s (H2) | confidence |
|---|---|---|---|---|---|
| P2 and opposite base mid floor, on the rail facing mid | Battle Rifle | 1 each = 2 | pistol | 30 | HIGH |
| Carbine 1 / Carbine 2 ledges, carbine side | Carbine | 1 each = 2 | plasma rifle | 30 | HIGH |
| Top mid centre platform | Energy Sword | 1 | shotgun (or rockets, her call) | 120 | HIGH |
| Bottom mid / street, under the sword | Brute Shot | 1 | rocket launcher if sword became shotgun, else needler | 90 | MED-LOW (post-patch layouts vary) |
| Each base bottom floor, inner corner | Plasma Rifle | 1 each = 2 | stays | 30 | MED |
| Ramp side, both ends near open ramp foot | Needler | 1 each = 2 | stays | 45 | MED |
| Ramp side, middle of closed ramp | Plasma Pistol | 1-2 | stays | 30 | MED |
| Base top floors (P3 and opposite) | SMG | 1 each = 2 (start weapon too) | assault rifle | 30 | MED |
| Each base, bottom floor doorway | Frag grenade | pair each = 4 | stays | 15 | MED-HIGH |
| Carbine side, under each carbine ledge | Plasma grenade | pair each = 4 | stays | 15 | MED-HIGH |
| none | Overshield / camo / equipment | 0 | add none | - | HIGH |
| none | vehicles | 0 | none | - | HIGH |

Start loadout H2 Slayer: SMG, 2 frags; CE port: assault rifle + pistol, 2 frags (CE Slayer default). Respawn points: 16, spread base floors (4 each base), ramp side (3), carbine side (3), street (2). Teams: Team Slayer bases = PINK vs BLUE, spawn in own base. Sightlines: top mid sees both P2 rails = the BR/pistol duel lane; keep the sword platform the only roof item.

Verification order: (1) decode H2 netgame equipment block (multiplayer session), (2) this file where it agrees, (3) MLG v-settings differ (sword moved, no brute shot): ignore, she wants default Slayer.
