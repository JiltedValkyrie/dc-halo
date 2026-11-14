# RENFAIRE REPORT: bugs we cannot fix or verify (Junior, 2026-11-14, updated for b9)

Open issues scanned: 289. Tables below: one line per issue (no paragraphs). A line may sit in two tables (the main reason first). "Needs her boot" = already coded or committed, only the check at the console is missing.

## needs real hardware (6)

| # | what | why it is stuck | what is needed |
|---|---|---|---|
| #24 | Rare hang while loading: disc read stuck on KOS Previous DMA re… | Flycast-only hang; carried KOS patch fixed it there | a console or GDemu load run |
| #28 | Modem packet loss: 6 minutes at 7% and a 12 s stall, cause unpr… | modem loss 7 % for 6 min, relay side only, cause unproven | a modem console run with the relay log |
| #277 | Frame read (PVR_FB_ADDR) is all black on her Flycast: LOOK eye … | Flycast cannot read the frame (all black) | a console or a Flycast fix |
| #339 | ONLINE SETUP (Setup VMU) fails, failure text flashes away, no r… | ONLINE SETUP real-console failure; fix coded, needs the disc config (#341) | console run on a disc with DIRDCE.CFG |
| #351 | Fishing rod controller reads as a pad: holds L forever and drif… | rod: KOS word == dual analog; name-only detection coded, name unverified on a real rod | a real fishing rod (or Flycast rod): name, d-pad, reel |
| #351 (type word) | Sega's spec word 0xFE063F00 equals a dual-analog pad's; detection is by the product name " Dreamcast Fishing Controller " only | name unverified on a real rod; its serial line `CONTROLS: pad type <word> '<name>'` is logged once per device | a real rod boot: send that line |
| #351 (clones) | The Interact Fission clone has another name and is not detected as a rod (it plays as a pad; its name is logged once) | a clone's name is unknown until someone plugs it in | the logged name of a clone, then one line in the name list |
| #31 | Online: other human reported invisible in a paired match, not r… | other human invisible in a paired match, never reproduced | a console paired run with the NET body rows |

## no repro (9)

| # | what | why it is stuck | what is needed |
|---|---|---|---|
| #10 | The Maw: no grenades or rockets found for the vent cores, force… | no reproduction on host or Flycast; read-only checks found nothing | a log or video from her boot of a current image |
| #12 | The Silent Cartographer: frame rate hitches | not reproduced / parked | a log or video from her boot of a current image |
| #13 | Two Betrayals: frame rate drops where 343 and Cortana share a s… | not reproduced / parked | a log or video from her boot of a current image |
| #20 | Campaign actors do not collide with the player or each other (n… | not reproduced / parked | a log or video from her boot of a current image |
| #21 | a10 Megg egg: Keyes must be live and killable on the bridge (Le… | not reproduced / parked | a log or video from her boot of a current image |
| #146 | Waterfalls look grey everywhere in the game (seen on d20 insert… | not reproduced / parked | a log or video from her boot of a current image |
| #167 | c40 x10 insertion: Chief holds no rifle in the port (Xbox: rifl… | not reproduced / parked | a log or video from her boot of a current image |
| #168 | Big maps: level culling drops some far polygons (Blood Gulch: g… | no reproduction on host or Flycast; read-only checks found nothing | a log or video from her boot of a current image |
| #188 | d40 engine louvres are probably static in the port (the Xbox cy… | not reproduced / parked | a log or video from her boot of a current image |

## cause unknown (5)

| # | what | why it is stuck | what is needed |
|---|---|---|---|
| #340 | b7: fast rainbow colours on the weapon (and elsewhere) in gamep… | fast rainbow colours on the weapon since the effects started running (b7); VRAM overlap hypothesis only | Cortana's diag row + a PARITYTEST run toggling each effect |
| #340 (VRAMMAP) | The VRAMMAP diag (a SERIAL_VERBOSE / PARITYTEST link wraps pvr_mem_malloc / pvr_mem_free) landed to test the overlap hypothesis; no result yet | needs a PARITYTEST boot with the rows read | her PARITYTEST b9 boot, the VRAMMAP rows in the serial log |
| #28 | Modem packet loss: 6 minutes at 7% and a 12 s stall, cause unpr… | modem packet loss, cause unproven | modem console + relay capture |
| #12 | The Silent Cartographer: frame rate hitches | frame hitches on The Silent Cartographer, no data | a serial log of the hitch (HITCHX rows) |
| #13 | Two Betrayals: frame rate drops where 343 and Cortana share a s… | frame drops where 343 and Cortana share a scene, no data | a serial log of the scene |
| #92 | MP Ivory Tower runs 10-20 fps with 3 bots (FRAMESUM 50-100 ms f… | Ivory Tower 10-20 fps with 3 bots; draw cost vs slab collision not split | a boot with FRAMESUM split (vis, bsp, models, physics) |

## waiting on Lamb2k or the server owner (11)

| # | what | why it is stuck | what is needed |
|---|---|---|---|
| #341 | Need the DCE directory config (DIRDCE.CFG) for the disc: server… | the disc has no DIRDCE.CFG: server origin, master public key, TLS CA are not in our repo | the three inputs from the server owner |
| #345 | Crossplay server owner questions: invite seal key binding, join… | invite seal key binding and join rate limit are server / browser-client decisions | answers: invite v2 yes/no, server rate limit |
| #345 (b9 text) | The crossplay wording and the names-disc note are in; the open questions stay the server owner's: invite seal key binding (v2 yes / no), join rate limit | the server owner has not answered; our side is done | answers; nothing is sent while the PR-review phase is local (her order) |
| #239 | PR #162 review: MP network robustness (lamb2k): tautological ha… | review/fixes sit on local feature branches; her order: nothing pushed or asked of Lamb2k until the phase ends | their side: server/PR decisions, then a boot |
| #240 | PR #220 review: cross-play support (lamb2k): SH4ZAM hand math, … | review/fixes sit on local feature branches; her order: nothing pushed or asked of Lamb2k until the phase ends | their side: server/PR decisions, then a boot |
| #241 | PR #221 review: modem cross-play (lamb2k): fake row shown as of… | review/fixes sit on local feature branches; her order: nothing pushed or asked of Lamb2k until the phase ends | their side: server/PR decisions, then a boot |
| #242 | PR #222 review: online setup (lamb2k): link never closed (116 K… | crossplay stack owned by the networking contributor | their side: server/PR decisions, then a boot |
| #60 | [PR55] Review findings index: online play, services and PC cros… | crossplay stack owned by the networking contributor | their side: server/PR decisions, then a boot |
| #208 | Crossplay: a PC host with vehicles breaks the Dreamcast client … | crossplay stack owned by the networking contributor | their side: server/PR decisions, then a boot |
| #250 | Native 8-player match ends after 28 s: actor placements full (2… | crossplay stack owned by the networking contributor | their side: server/PR decisions, then a boot |
| #249 | b12 full image lacks XPLISTCA.DER / XPPINS.CFG (disc target ski… | crossplay stack owned by the networking contributor | their side: server/PR decisions, then a boot |
| #245 | Tests fail on tip: online_setup_page_test (second A leaves the … | crossplay stack owned by the networking contributor | their side: server/PR decisions, then a boot |

## data we do not have (4)

| # | what | why it is stuck | what is needed |
|---|---|---|---|
| #341 | Need the DCE directory config (DIRDCE.CFG) for the disc: server… | DIRDCE.CFG inputs (url, key, CA) | from the server owner |
| #345 | Crossplay server owner questions: invite seal key binding, join… | server admission code is not in our repo | the server owner's answer |
| #21 | a10 Megg egg: Keyes must be live and killable on the bridge (Le… | retail Megg/Keyes chain: Keyes not in play in the port | data for a live Keyes + 11 creatures (a design decision first) |
| #351 | Fishing rod controller reads as a pad: holds L forever and drif… | real rod product name and axis behaviour | a real rod |

## design decision (hers) (4)

| # | what | why it is stuck | what is needed |
|---|---|---|---|
| #236 | PR review: decisions for her (dce_compact SH4ZAM vs verbatim, v… | PR review decisions for her (compact codec, v41 refusal, setup) | her yes/no per item |
| #169 | EPIC: human-like MP bots trained from her recorded play (jump /… | human-like MP bots from her recorded play | her recordings + persona sign-off |
| #22 | Retail easter eggs: Megg, Madrigal cue, Keyes pipe, Thirsty Gru… | retail easter eggs (Megg, Madrigal, Keyes pipe, Thirsty Grunt, Rex) | her pick of which to build |
| #208 | Crossplay: a PC host with vehicles breaks the Dreamcast client … | PC host with vehicles breaks the DC client | her order was: leave crossplay to the networking owner |

## needs her boot (134)

| # | what | why it is stuck | what is needed |
|---|---|---|---|
| #2 | 343 Guilty Spark: energy bridges do not activate, level unbeata… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #6 | Keyes: frame rate collapses after leaving the Covenant ship (co… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #7 | Truth and Reconciliation: uneven frame time in the exterior pre… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #8 | The Library: COULD NOT LOAD LEVEL c20_3 (Loading level geometry… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #9 | Saves: 'Save from another build' message repeats, saves only on… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #14 | Player has no out-of-bounds recovery (fall below the map never … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #15 | Epic: per-frame AI probe budget for the collision frame-rate lo… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #25 | Online guests don't see other players' explosions (PR #1 networ… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #27 | Blood Gulch and other maps: fog colour shows through the sky do… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #29 | Online guest passenger: personal weapon has no sound or flash, … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #37 | Dropped weapon hangs in the air after a revert | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #38 | Blast scorch decals float, show a thin edge line, and sizes are… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #39 | Skulls: held skull lost on load or cutscene; no arms, no swing,… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #42 | a10 FIREFIGHT / OUTPOST bodies have no walk clips (sliding) | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #46 | AI walk speed slower than the original; airborne legs finding o… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #48 | Pause menu: SAVE AND QUIT label, notes run to 3 lines, Skulls n… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #51 | OUTPOST: story wiring with player-sex tokens, romance rules, 11… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #53 | a30: ally voices (Bisenti, Fitzgerald, crewman) and chatter not… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #54 | Dev START POINT spawns mid-air on c10 interior BSPs, c20_2-4, d… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #64 | [PR55 S2-1] KCP receive window stays 128 segments on BBA; heap … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #70 | [PR55 S2-7] 16-connection cap counts live WebSockets; kit sets … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #76 | MP postgame scoreboard blank after the 2nd match (Team Slayer, … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #77 | MP lockout: the jets do not push the player up | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #78 | Relay: a guest leaving stops the host taking INPUT from the oth… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #79 | Saving: no checkpoint autosave; player saves from the pause men… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #80 | OUTPOST terminal: buy Adrenaline (self-revive, max 3 per run, 2… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #81 | OUTPOST: terminal and start menu must draw on top, HUD text (wa… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #82 | Staging merge: AI danger and remote human share flag bit, MP-en… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #83 | Staging merge: FIND MATCH browser shares achievements page ID, … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #89 | Lag spikes hang the frame at MP match start and in campaign (se… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #91 | MP: CARNAGE REPORT title and status line draw over the HUD shie… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #97 | MP: bot assault rifle fires far too fast | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #98 | MP Team Slayer Blood Gulch: enemy team spawns near, should spaw… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #100 | MP: players walk through all vehicles; vehicles never splat or … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #101 | H2 arenas (Ivory Tower, Lockout, Midship, Zanzibar) textures lo… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #103 | a10 x10 first cutscene: engines are black, CE has a white-blue … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #104 | a10 Autumn exterior is very low res; planet in the skybox shoul… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #105 | c20 Library: round disc lifts appear only when you stand in fro… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #106 | c20 end / next level opening: teleport effect shows before Cort… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #107 | Library-console scene: computer console hologram missing most d… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #108 | Library cutscenes c20x20 + c40x10: lighting far off, missing li… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #109 | c20 Library gameplay: too bright vs CE, and the baked cross rel… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #110 | Light fx are far too bright everywhere (blown-out white beams/g… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #114 | Campaign blocker: lift comes down with 3 grunts + elite near th… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #115 | FIREFIGHT/OUTPOST a10b fails to load after playing The Maw and … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #116 | a10 cafeteria (mess hall): many floating objects | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #117 | OUTPOST: free starting adrenaline on EASY, and adrenaline becom… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #119 | Skulls: cannot turn them off, stuck unable to earn achievements… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #120 | The Maw: Johnson's marines stand lined up along the wall in run… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #122 | a10 campaign: physics/collision hitches 100-170 ms on a10c, a10… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #127 | Jet glow (F57 / F111): broken, shut off since 10-31: Pelican-si… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #128 | OUTPOST EASY mission 1 (step 0, the 1-star contract) is too har… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #129 | OUTPOST: +1 SUPPLY per wave cleared on a FAILED run (8fa5b388) | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #130 | Enemy voices at 8 kHz on c10 and d20 so no voice block is NOT l… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #132 | SH4ZAM sweep: replace hand-written maths with SH4ZAM everywhere… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #137 | Collision files at -O3: PARITYTEST A/B build switch (COLLISION_… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #138 | a50 memory gate FAIL on b8: a50_muster 1,333 KB and a50_hangar … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #139 | a50 hangar runs about 13 fps (frame 70-85 ms, CPU-bound): c_sto… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #140 | Campaign: stealth elites (active camo) are not transparent (b8,… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #141 | Dropship tractor beam and Covenant shield effects draw as a WHI… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #142 | Covenant bubble shields (scenery c_field_generator) never colla… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #157 | LEVEL_MODELS_O3: PARITYTEST A/B build switch, 20 hot level.c mo… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #194 | a30 spire beam: core glow + boom loop all the time, blast out o… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #196 | Flood pop flesh particles: black transparency key colour shows … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #198 | Warthog headlights skinny / too far forward; brake lights shoul… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #199 | CRT filter: Dad's TV done (her OK); GRAMPA'S TV heavy row (NTSC… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #200 | Pillar of Autumn hull lettering missing on our Autumn ship (a10… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #202 | Multiplayer maps: vehicles have no driving sounds | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #203 | MP: vehicle respawn missing (PC-variant option; no create / del… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #204 | MP: trees can be walked and driven through | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #205 | Vehicle run-over damage (Scorpion, Ghost, Warthog) unknown / ma… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #206 | MP announcer sometimes cuts out | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #207 | MP bots should flip vehicles upright like a real player (bot fe… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #210 | 320x240 + REC ROOM: the whole frame sits low (black band on top… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #211 | MP: a 300 ms stall at the first bot hit (rumble reads the scena… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #212 | First-boot / new-build filter prompt: ask players if they want … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #213 | MP: team King / Oddball time calls (ids 4-7, ~99 KB) are not ba… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #214 | Skulls: not visible in the world, not in your hands when picked… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #215 | Pause menu: ask before RESTART CHECKPOINT / RESTART LEVEL (she … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #216 | a10f BSP switch: 25 hitches of 100-210 ms in 'physics' during t… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #217 | Lens flare halos for the nebula, spire blast, Guilty Spark, far… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #218 | Eye adaptation / exposure: darken the surround and push bright … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #219 | MP team spawns: players spawn at the opposite team's base / nea… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #227 | MP bots: Boarding Action stuck spots, ladders and warp gates, a… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #228 | MP bots in Team Slayer stay in their base: no seeking the enemy… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #230 | MP bots fire the AR at long range with a good pistol in hand: g… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #231 | Carnage report is hard to read under the Den (REC ROOM) filter:… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #232 | MP: a bot at the top of a Blood Gulch tower shows its name tag … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #233 | MP bot Valkyrie (Tango) runs across the map instead of rushing … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #234 | HUD SCALE video option (default 100 %) and one HUD scale for 32… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #246 | MP online match (mp_mode 2): the host player's grenade never le… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #247 | REMAP: START clears a binding, then the page waits for input ag… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #267 | c40: level not completable, no step to destroy the Pulse Genera… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #268 | ROOM+LAMPS does nothing in b2 PARITYTEST: no room lighting, no … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #269 | a30 bridge cutscene in the THEATRE: bridge never extends (whole… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #270 | a10 bridge big holo display: no blue at the foot (b1 and b2, fi… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #271 | Online: generate the console key silently, no wiggle gather scr… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #272 | No Wraith ever fires at the player (AI-driven vehicles do nothi… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #273 | shz_expf is inaccurate at small arguments: time-step easing run… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #274 | LOOK system: two-way eye adapt, per-level GRADE, bloom (researc… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #275 | sh4der-core effect library: glow, warp, trail, lens, focus / vi… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #276 | Flashlight: a player action you turn on / off like OpenCE; Drea… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #278 | KOS direct render prototype on one heavy level.c draw path, mea… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #279 | a30 hologram panels show the bridge's scrolling texture instead… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #280 | a30 play: Texture upload failed (tag 1950, 23 KB with 31 KB VRA… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #281 | Characters in cutscenes idle on two keyframes and snap instead … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #282 | BALANCED+ preset: LIGHTS default to MAX (her order) | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #283 | Next build ignores settings saved by older builds (settings gen… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #284 | Exiting the Warthog puts her back in it and she cannot move (ca… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #285 | c40 driveable Banshees spawn partly sunk into the floor (the pa… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #286 | c40 Banshee despawns (fades out after ~1 s) after a zone / BSP … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #287 | d20 (Keyes) rework for b7: CPU-bound, Tris 12,110, heavy Flood … | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #288 | d20 captain cutscene: Flood Keyes (keyes_flood) invisible, Chie… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #289 | d20: COULD NOT LOAD LEVEL d20_hangar: no contiguous 3.54 MB blo… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #291 | Vertical and horizontal look speeds wildly different on b6 (set… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #292 | Reload hard to trigger since the flashlight shares the reload /… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #294 | Cutscenes: force SIMPLE lights (moving lights too stressful), g… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #295 | Flashlight default: SPOT C look (her pick, b6) | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #296 | Skyboxes (all maps except a10) warp with camera angle over larg… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #297 | Blown-up Banshees at the start of a map just fly off instead of… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #298 | Banshee contrails missing on every map except the d40 intro | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #300 | Manual flashlight turns off on a BSP chunk change; it should st… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #301 | PARITYTEST serial log floods (4.8 MB b5 log, ~7.5 min of serial… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #302 | a30 grass: widen the ground-tuft ring to 8 wu (~120 cards) with… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #303 | Halo uses the SH4DER-PVR library: every effect wired in DEBUG r… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #304 | d20 Keyes mission: off-screen models and AI cost the frame (LOD… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #305 | Pause menu v0.81 b2: OBJECTIVE text runs off the right edge (no… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #309 | Launcher skips required pymeshlab and campaign bake fails at BSP | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #310 | Reuse locked static chunk-visibility bakes for existing maps | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #313 | Launcher build fails on a fresh setup: OpenCE checkout lacks th… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #328 | Flood captain (Keyes, d20) far cut: 2,650 -> 1,294 triangles, h… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #350 | Hunters fire from their faces instead of their cannons | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #352 | Godrays: sun share is 1.0 where the occlusion probe does not ru… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #353 | d20 (Keyes) end: after Cortana says to take a Banshee the Bansh… | fix coded or committed, not booted | her boot of the next image: the b8 page line |
| #347 | CLASSIC + MOUSE scheme: the pad moves, the mouse looks and fires (platform UI) | fix coded or committed, not booted | her boot of b9 with a Maple mouse: look, fire, grenade, side melee, wheel zoom / weapon, no-mouse falls back to CLASSIC |
| #354 | Multiplayer and Firefight run with the Effects floor (every non-light Effects and CAMERA value forced off, rows dim) | fix coded or committed, not booted | her boot of b9: a match and a Firefight run with the dim rows, frame rate, the campaign unchanged; OUTPOST stays inside the gate until she says otherwise |
| #351 (EXP layer) | FISHING ROD (EXP): tilt looks and turns, swing is melee, reel is fire, hold X readout | coded, not booted; the numbers (dead zone, flick strength, reel speed) are first guesses | a real rod, or Flycast's: read the X-hold readout (type word, name, axis signs), send it, one small patch sets the table |

## tracker rows CODED and waiting for a boot, with no issue number (172)

Row ids only (docs/plans/FEATURE_GAPS.md has the boot line of each): F-XP-MODEM-PROFILE; F-XP-RESPAWN-RESCUE; F-XP-ONLINE-SETUP; F-XP-SETUP-RENEW; F-XP-SETUP-LOOK; F-XP-POSTGAME; F-XP-VMU-LEADERBOARD; F-XP-REVIEW-20261109; F-PVP-DCE-DIRECTORY; F-HOST-LISTING; F-MENU-LOGO-NATIVE; F-TITLE-LOCKUP; F-PARITY-EVADE; F-AI-DANGER; F-AI-GRENADE-DANGER; F-OUTPOST-BOT-LOOT; F-RIDER-JERK; F-HEAP-DIET; F-C40-SERIAL; F-CINE-LOAD-REJECT; F-ANIM-DAMAGE-CUSTOM; F-SERIAL-TIER; F15.camo; F-MP-BOT-AMMO; F-MP-BOT-TAKE; UI-13; UI-09; F-MP-SEX-DEFAULT; F-MP-BOT-QUIRKS; F15.hear; F15.gren; F15.avoid; F15.aim; F15.skip; F-MP-DEBUG-OFF; F15.e.first; F15.names; F15.flag; F-MP-EULER; F15.ball; F-MP-SAIRA; F15.itemrest; F15.botsfx; F15.exec; F15.tele; F15.b; F15.mode5; F15.mode6; F15.mode7; F15.mode8; F15.mode10; F15.mode15; F21; F21-S2A; F21-S2B; F21-S2C; F21-S3; F26; F28; F52; F29; F30; F32; F-C10-X50; F-DETAIL-TIE; F-X1-SCREEN-FX; F-X1-VIDEO; F-VEHICLE-HULL-FIT; F-FLASH-LOOK; F-NOTES-NEUTRAL; F-FLASH-TUNE; F-FLASH-SPOT-C; F-LIGHT-MODES; F-CAM-CUT-OBSERVER; F-FLARE-HEADERS; F-VMU-LOADOUT; F-SPAWN-DIAG; F-SPAWN-CAP; F33; F35; F38; F47; F-CINE-BANSHEE-RIBBON; F57; F58; F57; F58; F59; F61; F-RADAR-512; F-AICA-AMBD; F-OUTPOST-SONG-RATE; F84; F56; F54; F80; F83; F-BOMBER-LOW; F-CUTSCENE-DETAIL; F85; F87; F-X70-SEAT; F128; F-MENU-REDO; F-RING-RELIEF; F-RING-SHEEN; F-VERSION-VV; F-MP-VERSION; F-CHECKPOINT-START; F-FF-DISC-PROMPT; F-POPUP-OPACITY; F-THEME-DOSSIER; F-DOSSIER-V2; F-FF-PASS1; F-FF-PASS2; F-LOADING-G7; F-MENU-LABELS; F-CREDITS-NAMES; F-CREDITS-TRIM; F-PRESETS-V43
