# Boot checklist (owed to her), from [QUEUE.md](QUEUE.md)

Junior, 2026-12-03. Every line: what to do, then what you should see, or which log line to send. Tracker rows in [FEATURE_GAPS.md](FEATURE_GAPS.md). Nothing here is built yet: the queue says no image until everything is done and you say go.

## Before the image (Lead, not her)

- After the first full bake run `python tools/verify_build_inputs.py --reuse-status` before the image. "output changed" on every map means a bake step writes different output each time: fix that step, never waive the gate.

## Campaign image: Flycast AND console

1. **#496 flicker.** Load The Library (c20), a10 and any other map. Start of the map: the picture should stay steady. No dark-bright flashes, no ghosting HUD, no flickering light effects. Send the log (the `SH4DER FX` rows and the `t N ms` column on the FRAMESUM rows).
2. **Freeze 30-60 s on The Library (3.4).** If it freezes again, send the log. A big gap between two FRAMESUM rows shows the stall.
3. **#497 floor depth.** The Library (c20) and b40, torch on: floor shows no z-fighting (flicker patches); the relief stays on the floor; a flat plate lying on the floor still shows over it.
4. **#497 light direction (b40 not verified).** Torch on a wall: the light should point UP. Tell us if it points down. This one is a test only, not release ready until you say it reads right.
5. **#498 Library floor.** c20 floor under the flashlight: lit all across, no dark patches in the middle of a floor piece. Also look at a50 and b40 floors: they should look the same as before. Send the `TORCH CELLS ... layered` row.

## MP image: console AND Flycast. Two Flycasts with DCNet ON found each other through the ONLINE LIST (FIND MATCH, a non-crossplay player-hosted room, 1/4 Team Slayer, named after the host's profile; her b33 test 2026-12-03, NOT the LAN list: whether LOCAL (LAN) works between two Flycasts is still untested). Joining that room crashed the host (#500). HEAD-TO-HEAD (IP) by the STUN address fails between Flycasts (DCNet is outgoing only); DCNet OFF: each Flycast is its own network, nothing is found. A real console as host works on a home network.

6. **#496 flicker** at match start: same as item 1. Send the log.
7. **Midship lifts (#499).** Each of the 5 columns glows and the halos rise. A hum rises as you walk to a lift and fades as you leave. A cue sounds when you step in. If a lift is silent or invisible, send the `MP lifts:` row.
8. **Midship platform crate.** The crate and pillars under the top of the chandelier are there and solid. The energy bridge to the top is back.
9. **Lockout and Cyclotron lifts:** same look and sound as Midship.
10. **Teleporter cue.** Bloodgulch and Sidewinder: a bot that jumps flashes both pads, and you hear it at both ends, also when it is not you.
11. **Goal waypoints.** CTF, Oddball, King, Race: a blue marker on the goal (not a gold triangle), larger when near, a distance number on the screen. Send the `HUD textures: N wanted, N failed` row: it must count the marker sheet, failed 0.
12. **Kill announcer lines.** CTF, King, Oddball, Race: kill streak lines are heard. The log shows no `SFX block ... NOT loaded` for rows 14-18. If one shows up, send the map name.
13. **Lobby countdown.** Join a PC host: "GAME STARTS IN n" counts down with the host. Host pauses: it clears at once. Host stops the countdown: it clears within 2 s. When the match begins it is gone.
14. **START SOONER.** Player host: each press takes 5 s off. Dedicated server: only LEAVE, no START SOONER.
15. **Room name.** Join from the list and by address: the lobby title names the room. A long name is cut. Press B, join another room: the new name shows.
16. **GAME OVER as guest.** Finish a match as a guest: the join page says GAME OVER (not THE HOST LEFT).
17. **Leaver (#494).** Two consoles in a match, quit one or pull its cable: the other plays on. Serial: "departed or stale unit dropped" at most once, no "host authority stopped".
18. **Hang watch (#494).** If a console freezes, send the serial log: it should name the step (HB / WD rows) or a CRASH class. Two matches in one boot: MATCHF1-3 each once per match.
