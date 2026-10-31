# OUTPOST music: sheet music (bonus)

Four songs written for OUTPOST, the after-the-war mode of Halo: Dreamcast Evolved.
The theme is Jilted Valkyrie's own hummed melody.

**Songs Copyright (c) 2026 Jilted Valkyrie.**

| Song | Where it plays | Length | Files in `sheets/` |
|---|---|---|---|
| A ROOM WITH A DOOR | OUTPOST hub theme | 3:15 | `a_room_with_a_door.*` |
| HOLD THE DOOR | contract loop, disc 1 (Covenant) | 2:25, loops | `hold_the_door.*` |
| THE WELD GIVES WAY | contract loop, disc 2 (Flood, QUARANTINE) | 2:30, loops | `the_weld_gives_way.*` |
| THE LONG WATCH | ending song, with lyrics | 3:45 | `the_long_watch.*` |

Each song has three files:

- **`.musicxml`**: the full score, every instrument, with chord symbols and lyrics. It opens in MuseScore, Dorico, Finale and Sibelius.
- **`.mid`**: a quick listen. It plays through plain General MIDI sounds, so it sounds like a sketch, not an orchestra.
- **`.score`**: the plain text the other two are built from.

The scores are in C: every note is written at the pitch it sounds. Tenors and contrabasses use octave clefs.

After editing a `.score` file, rebuild the other two with:

```
python tools/music/score2xml.py docs/music/sheets/a_room_with_a_door.score docs/music/sheets/hold_the_door.score docs/music/sheets/the_weld_gives_way.score docs/music/sheets/the_long_watch.score --out-dir docs/music/sheets
```

How the songs were designed, the Halo references they borrow from, and the music-generation prompts are in [docs/archive/outpost/OUTPOST_MUSIC.md](../archive/outpost/OUTPOST_MUSIC.md).
