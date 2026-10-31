# OUTPOST music: four songs (prompts, Halo DNA, full scores)

**Status (2026-10-27): her four final songs are in the game (tools/assets/outpost_music.py). A ROOM WITH A DOOR plays the OUTPOST opening and the reader's somber pages (both discs); HOLD THE DOOR the COVENANT fights, THE WELD GIVES WAY the FLOOD fights, the two in turn (gapless playlist) the QUARANTINE fights; THE LONG WATCH the ending page (both discs); No God Amongst Men TERMINUS from wave 8. Svet Sinteze and AnniH8tion are gone. Streams: 22050 Hz stereo DCM2 (32000 Hz did not fit disc 2); fight copies: mono 32 kHz ADPCM in /cd/ffmusic on both discs. Not booted, not heard.**
`src/outpost_music.h`, `tests/test_outpost_music.py` and `docs/archive/outpost/OUTPOST.md` (lines 425-428) still say OUTPOST adds no music; they change only when she approves real takes.
OUTPOST is a DCE departure (`docs/archive/outpost/OUTPOST.md`), so OpenCE has no OUTPOST music to follow. The only OpenCE source used here is the looping-sound layout (see the loop rule below).

**Songs Copyright (c) 2026 Jilted Valkyrie.** The sheet music is the bonus in [docs/music/sheets](../../music/sheets) ([docs/music/README.md](../../music/README.md)).

## Her rulings (2026-10-26)

- **Four songs:** hub theme, Covenant contract loop, Flood and QUARANTINE contract loop, ending song. ROSTER, TALK and CODEX keep Under Cover of Night; ARMOUR UP keeps the Pillar of Autumn opening.
- **Key:** E for the hub theme and the ending. The loops must be more energetic, because the play is fast.
- **Lyrics:** rewritten from the OUTPOST story, for the ending song only.
- **Her opening:** a hummed melody (21 bars, F minor, q = 123). Her words: "it's just a hum ... not a bible ... something similar (and much better, more orchestral)". Her pitches and phrase shapes are kept; her timings are not.
- **Sheet music** goes in `docs/music/sheets`, as a bonus.
- **Copyright:** "Copyright (c) 2026 Jilted Valkyrie" on every song.

## Why the first prompts did not sound like Halo

The first set is `<scratch>` (kept, unchanged).

- **Key:** D minor "with Dorian warmth". Halo's home is E Dorian, and its raised sixth is the chant's colour.
- **Instruments:** felt piano, female humming, frame drums and "noble horns" are film-trailer stock. Halo CE is a male chant, a small string section, deep tribal drums and synth grooves.
- **No form.** The Halo Theme is chant, string drive, chant again.
- **Impossible metre:** "alternating 7/8 and 4/4". ACE-Step's `timesignature` takes only 2, 3, 4 or 6.
- **No loop:** the combat cue faded out. In-run music is a hard whole-file loop.
- **Note names in captions** ("D-A-G-E") do nothing; ACE-Step cannot read notes from text.

## Halo DNA (sourced)

| Game, track | Fact | Used in |
|---|---|---|
| CE, Halo Theme | E Dorian. Chant 4/4 at 95 bpm, middle 12/8 at 120, chant again. The chant has 4 phrases, 28 notes (7 x 4). Low strings play triplets, each followed by a leap of an octave, then a ninth, tenth, eleventh, then reset. Recorded with 4 violins and 2 cellos, tribal drums, reverb on strings and choir. | Song 1 form; the drive in songs 1 and 2; her theme cut to 4 x 7 notes |
| CE, Music of Halo | O'Donnell drew on his study of medieval music. The score is Gregorian chant, string orchestra, percussion and "a bit of a Qawwali voice". | Open fifths and octaves (organum) instead of thirds at the ends |
| CE, Under Cover of Night | Slow synth melody over a busy bass line, drums, occasional chants; a "mood groove" heard during play on Truth and Reconciliation. | Loops are grooves, not one climax after another |
| CE, Covenant Dance | Sampled percussion (main rhythm loop, Miya Daiko kick and rumble, snares, timpani), synth bass, synth pad, monk chorus in time with the beat over a Halo Theme variation, a higher synth melody later. Plays in Truth and Reconciliation, Assault on the Control Room, Two Betrayals, Keyes. | Song 2: synth bass, congas and snare, chant in time, synth lead |
| CE, Lament for Pvt. Jenkins | String orchestra, a dark drum hit that returns about every 7 seconds and changes the chord, scrambled high notes tied to the Flood. | Song 3: big drum every 4 bars (7.5 s), scrambled high violins |
| CE, Dust and Echoes | Reversed strings, male choir, eerie ambience, a sombre Halo Theme variation. | Song 3: reversed viola swells, breathy male choir |
| Halo 2, Unforgotten; Halo 3, Never Forget | High strings and piano, legato. A published piano arrangement of Never Forget is in E minor, 3/4, about 80. | Song 4: piano, legato strings, 3/4 at 80 |
| Halo 3, One Final Effort | Live orchestra with grand piano as the main instrument; a five-note E Dorian piano melody. | Song 4: piano carries the theme |
| ODST, Deference for Darkness (Rain); Prepare to Drop | Rain opens with four piano chords over high strings; a tenor saxophone three-note cue. Prepare to Drop: alto sax on three dissonant notes (A flat, G, C), then a brisk 6/8 with piano and timpani. | Song 1: saxophone cue C-B-E (the same shape) over dry piano |
| Reach, Tip of the Spear | Low strings invoke the Halo Theme triplet rhythm; synths and digital effects with percussion. | The triplet figure in songs 1 and 2 |
| Halo 4 | About half orchestral, half electronic. 16 male tenors and basses, 10 women from the London Bulgarian Choir, 50-piece orchestra. Promethean (Forerunner) fights: bassy synth sweeps, pulsing electronics, electronic percussion. | Song 3: sentinels are Forerunner, so they get Halo 4's pulse and the women's voices |
| Halo 2, MJOLNIR Mix | Steve Vai's electric guitar over the theme. | Not used: OUTPOST is quiet and working-class, not rock |
| OpenCE `source/sound/sound_definitions.h:150` | A looping sound track is start, loop, stop, plus an alternate loop and alternate stop, with fade in and out. | Loops have no start or stop; the 4-bar thin section is the "alternate" inside one file |

Design choices that are ours, not Halo facts: the climax near 0.62 of the length, the 16 + 4 bar loop cycle, the 3+3+2 "limp" for the Flood, the women singing a second apart, and the anvil knocks.

## The numbers

| Rule | Number |
|---|---|
| Halo chant | 4 phrases x 7 notes = 28 |
| Her theme | 4 phrases x 7 notes = 28 |
| Ending chorus | 4 lines x 7 syllables = 28, sung one syllable per note of her theme |
| Halo tempo step, chant to drive | 95 to 120 bpm, +26 % |
| Song 1 (chant pulse) | 96 bpm; the drive keeps the pulse and switches to triplets |
| Song 2 drive | 132, +10 % over Halo's 120 |
| Song 3 | 128 |
| Leap series | 12, 14, 15, 17 semitones (octave, ninth, tenth, eleventh) |
| Dorian sixth | major sixth 5:3 instead of the minor sixth 8:5 |
| Endings | bare fifth 3:2, no third |
| Song 1 climax | bar 49 at 2:00 of 3:15 = 0.615 |
| Song 4 climax | final chorus, bar 65 at 2:24 of 3:45 = 0.64 |
| Loop cycle | 16 full bars + 4 thin bars = 20; 4 cycles = 80 bars |
| Song 2 length | 80 bars x 4 beats x 60 / 132 = 145.45 s |
| Song 3 length | 80 bars x 4 beats x 60 / 128 = 150.0 s |
| Bar lengths | song 1: 2.5 s, song 2: 1.82 s, song 3: 1.875 s, song 4: 2.25 s |

## Her theme

Her hum is in F minor at q = 123 with pitch-tracker wobble: octave jumps, A against A flat, B against B flat.
The setting keeps her four phrases in order and nearly note for note. It moves them down a half step to E, gives them even chant values, drops the wobble notes, and trims each phrase to 7 notes.

| Phrase | Her hum (F minor) | Setting (E Dorian) | Shape |
|---|---|---|---|
| A | F . E Eb . B C B . Eb D | E . D# D C# . B D . C# | Held keynote, a sigh down by half steps to the Dorian sixth |
| A' | F E C . C Eb E . Eb | E D# B . B D . D# . D | Reaches up to the leading tone D#, which sinks to D |
| B | C B Ab . G B Bb . C B C G Ab E | B A# G . F# A . G . D# | Low answer around the fifth; ends on a held D# |
| B' | Bb Ab Bb Db C . Bb B C | A G A . C B . A# B | The flat sixth sighs to the fifth; ends open on B |

Her line already does what Halo does: it falls onto the raised (Dorian) sixth, and its leading tone never resolves upward; it sinks to the flat seventh.
The suite keeps that: in the melodies the D# sinks to D. The one planned exception is the end of the bridge in song 4, where the choir's D# rises to E as the final chorus begins.

## The four songs

### 1. A ROOM WITH A DOOR (hub theme)

- **Plays:** OUTPOST hub, MISSIONS, CONTRACT, DEBRIEF and BASE pages (today they play the title theme). Menu stream, whole-file loop.
- **Story:** a sealed room on a dead refit platform at the edge of the Alpha Halo debris, 2554. "Its hull is open to the vacuum in three places and sealed in one. That one is enough."
- **Score:** `a_room_with_a_door`. 15 parts: tenor sax, horns, trombones and tuba, timpani, taiko and toms, piano, synth pad, men's choir, strings.
- **ACE-Step:** 195 s, 96 bpm, time signature 4, E minor, seed 255401, instrumental, 2 s fade.

| Bars | Time | What happens |
|---|---|---|
| 1-2 | 0:00 | Low E drone (pad, contrabass), one high violin B, ppp |
| 3-10 | 0:05 | A and A': her theme as a men's chant in octaves, cathedral reverb; strings add Dorian chords |
| 11-18 | 0:25 | B and B': her answer on cellos over a B pedal, choir humming; horns enter |
| 19-30 | 0:45 | Drive in 12/8: the Halo low-string triplet figure, taiko; violins take the theme at bar 23 |
| 31-38 | 1:15 | Horns sing B and B' over the B pedal |
| 39-48 | 1:35 | Choir and all strings play the theme in four octaves; trombones; build on C and D |
| 49 | 2:00 | Climax: bare fifth E-B, fff, then a short silence |
| 50-61 | 2:02 | Breathy tenor sax (cue C-B-E, then A' and B') over dry piano, pizzicato bass, high harmonics |
| 62-73 | 2:32 | The chant returns: A, A', B' |
| 74-78 | 3:02 | Amen: A over E, then the bare fifth fading out |

### 2. HOLD THE DOOR (contract loop, disc 1)

- **Plays:** in contracts 1-14 (Covenant, with WAR GAMES 1 and 2). In-run loop.
- **Story:** "Hold the door. Hold the line. Whoever holds earns the suit." Covenant remnant salvagers on the ring.
- **Score:** `hold_the_door`. 15 parts: horns, trombones and tuba, timpani, taiko and toms, snare and hand drums, synth bass, synth pad, synth lead, men's choir, strings.
- **ACE-Step:** 145.45 s, 132 bpm, time signature 4 (felt as 12/8), E minor, seed 255402, instrumental, no fades.

| Bars | Time | What happens |
|---|---|---|
| 1-16 | 0:00 | Groove: triplet-leap cellos, synth bass, congas and snare backbeat, taiko on every beat, pad; choir stabs from bar 9 |
| 17-20 | 0:29 | Thin: drums and cellos only |
| 21-28 | 0:36 | Horns and violins state her theme (A, A') |
| 29-36 | 0:51 | The monks chant B and B' in time with the beat over a B pedal |
| 37-40 | 1:05 | Thin |
| 41-56 | 1:13 | Saw synth lead with violins: the sigh as a fast riff, then a climbing arpeggio run to a held D# |
| 57-60 | 1:42 | Thin |
| 61-68 | 1:49 | Tutti: theme in horns, choir and violins across three octaves |
| 69-76 | 2:04 | Violin runs over the groove chords; snare rolls into the thin bars |
| 77-80 | 2:18 | Thin, then straight back to bar 1 |

### 3. THE WELD GIVES WAY (contract loop, disc 2)

- **Plays:** in contracts 15-27 (Flood, then QUARANTINE: Covenant, Flood and sentinels together). In-run loop.
- **Story:** contract 8: "something knocked. Twice." Contract 23: the welds broke. The Flood woke because of the salvage.
- **Score:** `the_weld_gives_way`. 16 parts: horns, trombones and tuba, timpani, low toms and taiko, electronic percussion, synth sub, synth pulse, bowed metal, women's voices, breathy men's choir, strings.
- **ACE-Step:** 150 s, 128 bpm, time signature 4, E minor (written E Phrygian), seed 255403, instrumental, no fades.

| Bars | Time | What happens |
|---|---|---|
| 1-16 | 0:00 | Two anvil knocks. Tom limp (3+3+2), sub pulse, contrabass tremolo, bowed metal on E and F, breathy choir, scrambled high violins, the sigh fragment E-D#-D in violins II, reversed viola swells |
| 17-20 | 0:30 | Thin: pulse, choir, one tom |
| 21-36 | 0:37 | Sentinels: electronic percussion and a pulsing synth; horns sing E-D#-D-C# low (bars 33-36) |
| 37-40 | 1:07 | Thin |
| 41-56 | 1:15 | The women: two voices a second apart slide down by half steps from E5 to A4, the theme melting |
| 57-60 | 1:45 | Thin |
| 61-76 | 1:52 | QUARANTINE: everything at once, the knocks again, the horn sigh twice, trombone tritone stabs |
| 77-80 | 2:22 | Thin, then back to bar 1 (the loop restarts on the knocks) |

### 4. THE LONG WATCH (ending song)

- **Plays:** the REWARD page and the reader for story document 29, which is titled THE LONG WATCH.
- **Score:** `the_long_watch`, with the lyrics under the voice part. 14 parts: contralto voice, horns, trombones and tuba, timpani, gran cassa and toms, piano, men's choir, strings.
- **ACE-Step:** 225 s, 80 bpm, time signature 3, E minor, seed 255404, sung in English, 4 s fade.

| Bars | Time | What happens |
|---|---|---|
| 1-8 | 0:00 | Piano alone plays her theme (A, A') in octaves; high strings enter |
| 9-24 | 0:18 | Verse 1: voice and piano |
| 25-40 | 0:54 | Chorus: her theme sung; legato high strings; the men's chant answers each line in open fifths |
| 41-56 | 1:30 | Verse 2: cello countermelody, soft horns |
| 57-64 | 2:06 | Bridge: quicker words, everything climbs |
| 65-80 | 2:24 | Final chorus: slow gran cassa and toms, warm brass, the choir sings her theme with her |
| 81-88 | 3:00 | Tag: the first two chorus lines, softly |
| 89-100 | 3:18 | Amen: piano plays B', choir A over E, then the bare fifth |

Lyrics. Every line comes from the story text in `tools/assets/outpost_story/` and `src/firefight_bots.h`.

```
[Verse 1]
We built a room from what was left,          (Reef: "Bram, I built a room today. It has a door. It shuts.")
A door that shuts against the cold.
A name was scratched beside the hatch;       (Kiln: "Somebody's name is still scratched by the hatch.")
I said his name aloud. It held.              (Kiln: "I said it aloud." / "Anja's charm. It held.")

[Chorus]
Hold the door and hold the line,             ("Hold the door. Hold the line.")
Rest your eyes, the watch is mine.           ("held the door while the others slept" / "The rest is the long watch.")
Chalk it white when it is done.              ("A held place is chalked white.")
Slow water wins. We're still here.           (Reef's saying; Lantern's "still here" on the net)

[Verse 2]
A tug is waiting for the word,               ("a tug pilot waits for a signal to come home")
A girl of twelve is asking when,             ("A girl of twelve writes to her father and asks when.")
A letter, read twice, on the dock,           ("A med tech on a dock reads a letter twice.")
We hold the door so they can sleep.

[Bridge]
Command sent thanks and named no one.        ("It thanked the detachment, named no one.")
I write it down so it happened.              (Quill's saying)
A number painted on a bunk,                  ("a bunk with a number painted on it")
A name upon the roster.                      ("and a name on the roster")

[Final Chorus]
Hold the door and hold the line,
Rest your eyes, the watch is mine.
Every place is chalked in white.             (the board at the end: every held place is white)
She keeps the chalk. We're still here.       ("put the chalk in her pocket and kept it")

[Outro]
Hold the door and hold the line,
Rest your eyes, the watch is mine.
```

## Prompts (ACE-Step)

The four requests are in `<scratch>`, in the format of the `ace-step-music` skill. They pass `--dry-run`. The captions run 486 to 502 characters; the limit is 512 (`ACE-Step-1.5/docs/en/INFERENCE.md`).
Captions describe sound in words. The model cannot read notes, so the scores reach a take only through cover mode (below).

```
& <gen-arts> .agents/skills/ace-step-music/scripts/generate_music.py --request <scratch> --output-dir <scratch> --dry-run
```

Drop `--dry-run` to generate, only on her word.

## From sheet music to orchestral sound

The `.mid` files are not the sound of the songs. They play the right notes through plain General MIDI instruments, so they sound like a sketch.
There are three ways to get real orchestral sound. None has been tried yet, and only listening can judge the result.

1. **ACE-Step from the captions.** This gives finished, produced-sounding audio. The notes are the model's own; the scores only shape the captions.
2. **Render the scores with orchestral samples.** Open the `.musicxml` in a notation program or DAW with good orchestra and choir sounds; MuseScore 4 with its free Muse Sounds is one option. This keeps every note. The quality depends on the sample library and the mix, and the synth parts need a synthesizer.
3. **Both.** Render as in 2, then give that audio to ACE-Step cover mode, which keeps the source's notes and redoes its sound. The helper now takes `task_type`, `src_audio` and `audio_cover_strength` (1.0 keeps the source, about 0.2 keeps only its style). Set `duration` to the length of the render.

```
{"tracks": [{"name": "01_room_cover_a", "caption": "<the song 1 caption>", "task_type": "cover",
  "src_audio": "<scratch>",
  "audio_cover_strength": 0.7, "duration": 195, "bpm": 96, "timesignature": "4",
  "keyscale": "E minor", "seed": 255401, "instrumental": true}]}
```

The Dreamcast sets a ceiling either way. Menu tracks today are stereo 16-bit PCM (DCM2) at 32 kHz, which is close to CD sound; 4-bit ADPCM at 22.05 kHz, if she picks it to save room, would lose some detail.
In-run loops are mono 4-bit ADPCM at 32 kHz, so songs 2 and 3 lose detail in game whatever the source.

## First takes (2026-10-26)

She approved the MIDIs for real generation, so the first takes use cover mode (route 3 above) with a quick stand-in for the orchestral render: each MIDI played through the Windows GS sound bank.

- **Sources:** `<scratch>`, 48 kHz, cut to the exact song lengths. For songs 1-3 the tail past the loop point is folded back onto the start. Song 4 is padded with silence.
- **Request:** `request_cover_v1.json`: the four captions (and song 4's lyrics) at cover strength 0.8 (close to the notes) and 0.5 (freer), seeds 255401-255404.
- **Takes:** `takes_cover_v2/<song>_cover80` and `_cover50`, one 48 kHz stereo WAV each, at 195.0, 145.44, 150.0 and 225.0 s. MP3 copies are in `takes_mp3`. Each take took 27-43 s on the RTX 2080.
- **Memory:** ACE-Step needs about 20 GB of committed memory at its peak. With no page file, every run crashed natively at the text-encoder offload. Since 2026-10-26 the PC has `a page file on a spare drive` (16-32 GB), and the runs work.
- **Loops:** song 2 came out 0.015 s short of its 80 bars; trim or pad to whole bars when packing.

## Fitting them into the game (later, on her word)

- **Slots:** song 1 replaces the title theme on the hub, MISSIONS, CONTRACT, DEBRIEF and BASE pages (`src/outpost_music.h`). Songs 2 and 3 become arena songs for the contracts (`src/discography.h`, `dialogue_music_start`). Song 4 plays on REWARD and in the document 29 reader.
- **Pins to change together:** `src/outpost_music.h` (its header says nothing is composed), `tests/test_outpost_music.py`, and `docs/archive/outpost/OUTPOST.md` lines 425-428.
- **Loops:** trim each take to a whole number of bars at a zero crossing before packing (145.45 s and 150.0 s). Song 2 and 3 changes happen at a wave start as a hard cut, so the thin bars are where a cut sounds least abrupt.
- **Disc room (facts from the lead, 2026-10-26).** OUTPOST and DISCOGRAPHY songs are stored as DCM2: stereo 16-bit PCM at 32 kHz, on both discs (`src/discography.h`, `tools/import-discography.py`, `docs/archive/audio/AUDIO.md`). She is removing two songs to make room: Svet Sinteze (all ten PURGATORY waves) and AnniH8tion (TERMINUS waves 1-9). No God Amongst Men stays. The new songs' format is not decided, and each disc's real headroom has not been measured yet.

| Item | Size per disc |
|---|---|
| Freed: Svet Sinteze and AnniH8tion as DCM2 | 54.9 MB |
| Freed: their arena ADPCM copies | about 3-4 MB, host map disc only |
| All four new songs as DCM2, 32 kHz stereo, 715 s | 91.6 MB, which is 36.7 MB more than is freed |
| All four new songs as ADPCM, 22.05 kHz stereo | 15.8 MB |
| Songs 2 and 3 as in-run arena ADPCM, mono 32 kHz | 2.3 MB and 2.4 MB, host map disc only |

- **ADPCM in the menus does not exist yet.** The menu player plays DCM2 PCM16 only (`src/musicstream.h`). The 22.05 kHz option needs a new file variant and a stream start in `src/audio.c`, a separate piece that has not started.
- **Arena slots:** songs 2 and 3 could take the arena slots the removed songs leave.
- **Nothing goes in the build or on a disc until she sends the songs.**

## Listening checklist for takes

- A male voice or the low-string triplets within the first 15 seconds.
- The raised sixth (C sharp) is audible in the chant.
- One climax only, near two thirds of the way through, then a cut to a single line.
- The endings are a bare fifth with no third.
- Loops: no click at the splice, no fade, no cymbal crashes.
- Song 3: the limp sounds like a limp, not a rock beat.
- Song 4: every word is clear, and the choir only answers until the final chorus.

## Sources

- Halo Theme: https://www.halopedia.org/Halo_Theme
- Music of Halo: Combat Evolved: https://www.halopedia.org/Music_of_Halo:_Combat_Evolved
- Halo Original Soundtrack: https://en.wikipedia.org/wiki/Halo_Original_Soundtrack
- Under Cover of Night: https://www.halopedia.org/Under_Cover_of_Night
- Covenant Dance: https://www.halopedia.org/Covenant_Dance
- Lament for Pvt. Jenkins: https://www.halopedia.org/Lament_for_Pvt._Jenkins
- Dust and Echoes: https://www.halopedia.org/Dust_and_Echoes
- Unforgotten: https://www.halopedia.org/Unforgotten
- One Final Effort: https://www.halopedia.org/One_Final_Effort
- Never Forget piano arrangement (key, metre, tempo): https://www.musicnotes.com/sheetmusic/materia-editions/never-forget-intermediate/MN0241706
- Deference for Darkness: https://www.halopedia.org/Deference_for_Darkness
- Prepare To Drop: https://www.halopedia.org/Prepare_To_Drop_(music)
- Tip of the Spear: https://www.halopedia.org/Tip_of_the_Spear_(music)
- Halo 4 soundtrack: https://gameinformer.com/b/news/archive/2012/08/22/halo-4-soundtrack-release-date.aspx, https://en.wikipedia.org/wiki/Halo_4_Original_Soundtrack, https://vip-develop.destructoid.com/?p=106318
- OpenCE looping sound layout: `<OpenCE checkout>/source/sound/sound_definitions.h` lines 150-188
- ACE-Step parameters: `<gen-arts>`, `acestep/inference.py`

Most Halo facts above come from Halopedia, a fan wiki. Keys and tempos there have not been checked against the official scores.
