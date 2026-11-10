# Crossplay first playtest: Flycast (BBA) to lamb2k's server, b12
Written 2026-11-10 by the networking session from source (feature/multiplayer), nothing here is boot-proven. Items marked ASK need lamb2k.

## 0. Image and Flycast
- Images: `halo-dce-v0.77-b12-full-mp0.33-PARITYTEST.cdi` (serial log FULL, use this one to log) and `halo-dce-v0.77-b12-full-mp0.33.cdi` (log QUIET). Crossplay is compiled in (MP_CHUPATHINGY=1), broadband profile (not the modem profile).
- The crossplay setting starts OFF at run time: turn it on in the menu (section 1).
- There is NO pins file on these images (no XPPINS.CFG): lamb2k's server is listed like any v42 server, but it is not shown first and not marked official. Find it by name in the list.
- Flycast: the DC needs the broadband adapter (BBA) emulated and a working DNS and internet route. The exact Flycast option names and whether his server needs a port opened are not known here: ASK. No network shows as "Could not reach the game list. Try REFRESH."
- Set the console clock/date right ("Set the console clock before connecting." otherwise): the list certificate is date-checked.
- A VMU online-setup record is needed ("Needs VMU online setup. Press A on REFRESH."). The b12 broadband hub has NO ONLINE SETUP row (it exists only in console-setup and modem builds), and F-XP-VMU-SEED (REFRESH runs the setup from the list) needs a DIRECTORY_CONSOLE_SETUP=1 build with the signed-time server. Where the record comes from on this image is NOT settled: ASK lamb2k at the playtest (the web tool may create it). If the list says "Needs VMU online setup", note it and stop; that is a finding, not a mistake.

## 1. Menu steps
1. MULTIPLAYER hub, FIND MATCH.
2. Row PC CROSSPLAY: ON. The list title then reads PC MATCHES (OFF reads DREAMCAST MATCHES).
3. JOIN: the signed list loads. A on REFRESH if it is empty or stale.
4. Pick his server, A to join. Bots are locked during crossplay ("No bots during crossplay."). Maps a PC does not have (MIDSHIP, LOCKOUT, IVORY TOWER) are faint ("Not available during crossplay.").

## 2. Grey list rows (cannot be joined)
"Runs a network version we cannot join." (not 42, and not 41 on broadband; a stock OpenCE host is v41: a broadband DC joins it since b13, a modem does not), "Dedicated servers cannot be joined." (public-list profile; see question 2), "This game is full.", "Map not on this disc.", "Mode not supported.", "Allows more players than we can join.", "This game is closed.", "This game has stopped reporting."

## 3. Cards after JOIN (STATUS line)
- ONLINE SETUP NEEDED: no VMU record / entropy. Do ONLINE SETUP.
- HOST VERSION DIFFERS: the host advertises a network version we cannot join (not 42; not 41 either on a modem), or is not distributed.
- HOST REFUSED THE CONNECTION: the host answered and refused (full, rules).
- GAME ALREADY RUNNING: the match runs and refused the join.
- CONNECTION ENDED: every other route failure: no broker reachable (within about 15 to 45 s), host did not answer (90 s), strict NAT (30 s), connection lost, host left. The card does not say which; the serial log does.
- List errors: "Security certificate is missing from this disc.", "Could not verify the game list's certificate.", "The game list could not be read. Try REFRESH.", "Not enough memory to load games."

## 4. What to log
- Use the PARITYTEST image, or DEBUG > SERIAL LOG on before the map load; a release image logs QUIET and the lines below are missing.
- Save the Flycast serial log in her serial logs folder. Look for `XPROUTE begin|state|end state=<n> fail=<text> in= out= heap= ms=`. The `fail=` text is the exact reason: "no signalling broker", "host did not answer", "could not reach host, strict NAT", "connection lost", "host left", "invite refused".
- Note: the server row name, time from A to the card, whether the list loaded, heap free at the join.

## 5. Ask lamb2k
1. Flycast: version or fork, BBA on, DNS and network settings (UPnP, port forwarding, host address), and whether his server needs any port opened for a Flycast guest.
2. v41 and v42: from b13 a broadband DC joins v41 (stock OpenCE, legacy wire) as well as v42 (compact wire); a modem stays v42 only. Which of his servers are v42; stock OpenCE hosts are v41 (OpenCE halo_port_limits.h:69, and the compiled pinned codec's advertisement carries 0x29). Is a v41 mode planned? Can his server be joined from the public list without being a pinned official one (dedicated servers)?
3. The invite file: 64 hex per server (first 32 = key hash, last 32 = token), 1 to 4 lines "invite TAB name". Are his invites still the same after the last rotation? A rotation needs a new XPPINS.CFG and a new image, no code. Until we have the file, his server is not first and not official.
4. Golden bytes: samples of message kinds 96 to 100 and the dce_compact.c blob hashes for 729a5af1 and 269a3232 (our compact decoder tests are self round trips only).
5. Which broker the PC hosts use (mqtt.chupathingy.org or the public ones) and whether his server is reachable through the brokers the DC uses.
6. Does his server treat the "dce" and "dce-modem" client-build records specially (stream slowdown, 10 silent ticks)?

## 6. Known gaps
- Nothing here has been booted.
- Broadband build: every line of a pins file would be official (D-2); not relevant without a file.
