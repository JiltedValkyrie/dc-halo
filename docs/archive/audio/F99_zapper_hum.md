# F99 proposal: zapper hum (a10 tutorial_hud_shield) as a looping sfx voice (junior, 2026-10-31, proposal only)

Tracker row: F99. Nothing built; src/level.c and tools are owned by senior.

## What is omitted today

OpenCE plays the lsnd `sound\sfx\weapons\plasma rifle\charging` with sound_looping_start / sound_looping_stop for the whole shield test of a10's tutorial. convert_campaign.py (~:1603) drops both calls with the note "A looping sound made of sfx clips has no scripted loop channel; omitted", and docs/archive/audio/AUDIO.md and docs/archive/campaign/CAMPAIGN_RUNTIME.md list it as the one omitted scripted sfx loop.

## AICA cost: none new (verified in the tree, not on a boot)

- `tools/assets/weapon_audio.py` already bakes this loop (`charge_loop(ht.load_map(name))`, default map a10) as play block `wpncharge`, `bsps=None` (every area), one mono looping entry, and `src/weapon_audio.c weapon_audio_load` preloads it at level load (`level.c:30321`, before ambience) for the player's held plasma weapon.
- So on a10a the clip is resident already (or the same block can be requested), and a second voice playing the same entry costs no extra AICA RAM, only one channel while the hum runs. a10a loads every sound block (no NOT loaded rows in the b11 log), so room is not the problem; a10b is the tight map (921 KB main RAM, five AICA refusals) and has no zapper.
- Open fact to check on a boot: the lsnd tag the zapper script names is the same tag as `charge_loop` finds. Not confirmed from the code alone.

## Proposal (smallest change)

1. convert_campaign.py: instead of omitting, emit the existing event kinds as two new events (`sfxloop` start / stop with the lsnd tag), only for tags in `self.sfx_loops`.
2. Runtime (campaign event handler, senior's file): on start, `sfx_loop_start(entry, vol, pan)` with the `wpncharge` entry from `sfx_block_find`; keep the channel in one static; on stop, `sfx_loop_stop(chan)`; `sfx_loop_kill` on level unload / pause teardown like weapon_audio_silence. Distinct from the player's held-gun loop (`weapon_audio.c` owns one channel); two loops at once is fine (SFX loop slots, `sfx_loop_count`).
3. Volume and pan: OpenCE scripted loops play at the scripted gain (script argument 2), centered, no 3D position (it is a scripted sound, not an attachment).

## OpenCE trace to confirm before coding (Scholar)

sound_looping_start in the scenario script; `game_sound.c` / `sound_manager.c` update_channel_for_looping_sound for the volume and pan handling.

Facts to pin with Scholar before coding (senior's review): (1) sound_looping_start's 2nd arg is an object: if the script names one, OpenCE plays it spatial at that object, not centered; (2) which tracks of the lsnd OpenCE plays (loop, start, end, detail) versus the one loop wpncharge bakes; (3) the 3rd arg gain, and sound_looping_stop versus the lsnd's end sound. With a charging plasma weapon held during the test there are two voices of the same entry: fine on the AICA (two loop slots), to be confirmed against OpenCE.

## Scholar's OpenCE trace (2026-10-31, high confidence unless noted)

- Same tag: a10 scripts.json tutorial_hud_shield sound_looping_start arg 0 = datum 0xEC4206CD = tag index 2765 = lsnd `sound\sfx\weapons\plasma rifle\charging`, the one charge_loop bakes.
- Args: object NONE (0xFFFFFFFF): unspatialized, centred, no falloff; gain 1.0. Path: hs sound_looping_start -> game_sound.c scripted_looping_sound_start (stops a previous scripted instance of the same lsnd; flags 0, so it does not kill music) -> unattached_looping_sound_start -> game_looping_sound_new, scale = gain.
- Tracks: ONE track, flags 2 (fade out at stop), gain 1.0, fade in 0, fade out 0.1 s; START = `plasma rifle\startcharge`, LOOP = `plasma rifle\charge`, no end sound, no alternates, no detail sounds. sound_manager.c process_looping_sounds plays the start, then the loop.
- Gain: master_gain(class) x track gain 1.0 x sound_scale_value(...scale 1.0) x source gain x fade x permutation gain; scale 1.0 = the "one" end of the gain modifier (formula high; modifier values not printed).
- sound_looping_stop -> scripted_looping_sound_stop sets the stop bit; no end sound, so a 0.1 s fade out.
- Two at once: fine; the script hum is its own looping-sound datum, the weapon's charge loop is the weapon object's own; only channel budget limits them. (The player holds no plasma weapon in the a10 shield test anyway.)

Consequence for the build: wpncharge bakes the LOOP only. Either also play `startcharge` once first (it is the weapon's own start sound, already played by weapon_audio via start_sound, so it is likely resident), or accept missing the onset as a small, stated departure. Fade out 0.1 s = sfx_loop_stop's ramp (a few updates). Centred, gain 1.0 = sfx_loop_start(entry, 255, 128) scaled as weapon_audio does (it uses 200; pick one and say).

## Boot check

The hum is heard through the whole shield test and stops at its end; the held plasma pistol charge hum still works; no AICA refusal row changes on a10a.

## Tracker

Move F99 to CODED when senior lands it; DONE after the boot.
