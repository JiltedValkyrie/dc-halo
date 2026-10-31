# OUTPOST glue: how the screens and the run call the chat, the story and the affinity

Halo: DCE DEPARTURE, not OpenCE: OpenCE has no OUTPOST layer. This is the call sequence for the code that draws the pages (d2: `menu.c`, `menu_draw.c`) and the run (the lead: `level.c`, `firefight_chat.h`). Everything named here exists, is host tested and is portable C except the two disc calls. `tests/test_outpost_story.py` pins the names below to the headers.

## 1. The files

Three repo-data files are staged beside every FIREFIGHT host by `tools/assets/build_map.py` (`FIREFIGHT_HOST_FILES`, `OUTPOST_REPO_FILES`; a file beside the host's own files wins):

| file | made by | read by | size |
|---|---|---|---|
| `outpost_roster.bin` | `tools/assets/outpost_roster.py` | `src/outpost_roster_data.h` (`opr_parse`) | 9 KB |
| `outpost_lines.bin` | `tools/assets/outpost_lines.py` (sources `tools/assets/outpost_lines/*.txt`) | `src/outpost_chat.h` (`oct_img_open`) | about 70 KB |
| `outpost_story.bin` | `tools/assets/outpost_story.py` (sources `tools/assets/outpost_story/*.txt`) | `src/outpost_story.h` (`ost_open`) | about 31 KB |

The OUTPOST menus run outside a level (no map is current), so `src/outpost_files.h` has the one disc call:

```c
size_t n;
void *lines_data = outpost_file_load("outpost_lines.bin", &n);   /* malloc'ed, NULL when the disc has none: the chat is then silent */
oct_img_t lines;
if (!lines_data || !oct_img_open(&lines, lines_data, n)) { /* no TALK page, no OUTPOST lines in a run: ffb_say stays */ }
...
free(lines_data);   /* when the page closes (a run keeps the lines for its whole length) */
```

`oct_img_open` and `ost_open` check the whole file (magic, sizes, sorting, every text offset) and return 0 for a bad or short file: never trust a file without them. The image holds pointers into the buffer, so free it only after the last use.

## 2. The TALK page (CODEX > a bot > TALK)

State kept by the page (all static, about 4 KB): `static oct_state_t talk_state;` (the no-repeat memory, zero it once per visit to the CODEX), the `oct_mem_t mem` built from the save when the CODEX opens (section 3), and the page's own 5 line log (the same `ffc_line_t` shape as the in-game panel is fine). The page's text area has to be at least `OCT_TALK_PANEL_W` (400) layout pixels wide for the speaker's name and a line (SMALL face, 100 %): every line is tested against that.

**Opening the page for bot `id` (a roster id 0..19):**

```c
uint8_t wheel[OCT_WHEEL_MAX];
const int n = oct_wheel(&lines, &mem, id, wheel, OCT_WHEEL_MAX);   /* the topics this bot can answer now, new ones first; page through them 8 at a time */
/* draw oct_topic_label[wheel[i] - OCT_T_GREETING] for each; the first line of the log is the bot's oct_reply for OCT_T_GREETING when she has not greeted yet */
```

**The player picks a wheel entry** `topic = wheel[sel]`. `oct_slot_kind(topic)` says whether a second pick is needed:

| kind | second pick | list to offer |
|---|---|---|
| `OCT_SLOT_NONE` | none | |
| `OCT_SLOT_BOT` (TEAMMATES?) | another bot | the recruited bots except `id`, `opx_people[b].callsign` |
| `OCT_SLOT_INTEREST` (LIKE...?) | an interest | the 16, `opx_interest_name[i]` |
| `OCT_SLOT_MISSION` (THIS PLACE) | an arena | the 8, `oct_arena_name[a]` (the cleared ones, or all) |

```c
oct_ask_t ask = { topic, other_bot_or_-1, interest_or_-1, arena_or_-1 };
char out[64];
oct_reply(&lines, &talk_state, &mem, id, &ask, out, sizeof(out));   /* never NULL, "..." when nothing applies; fills %T %B %M %I; marks the bot's flag in mem.bot_flags[id] */
/* log: (the player's own words: oct_topic_label of the pick, or the typed text) then the bot's `out` under opx_people[id].callsign */
oaf_chat_topic(&run, id, topic - OCT_T_GREETING);   /* affinity: +1 the first time per run, at most 3 topics a bot a run; run = the page's oaf_run_t (see 4) */
```

**A typed line (keyboard):** `oct_parse_t p; oct_parse(text, &p);` then `ask.topic = p.topic; ask.other = p.bot; ask.interest = p.interest; ask.arena = p.arena;` and the same `oct_reply`. On the TALK page the old orders do nothing; in a mission `oct_wants_order(&p)` tells an order ("cover me") from a question: an order goes to `ffc_player_text` as before.

**Leaving the page:** write `mem.bot_flags` back to the save (d2's `outpost_save.h`), and the affinity bytes from the run tracker at the end of the run (section 4), not here.

## 3. Building `oct_mem_t` from the save

| `oct_mem_t` field | from |
|---|---|
| `tag[5]` | the profile's TAG, 4 characters + NUL (`ffc_set_player` takes the same string) |
| `gender` | `OAF_GENDER_MALE` / `OAF_GENDER_FEMALE` |
| `romance` | the profile switch (default 1) |
| `backstory[5]` | the five bytes, indexes `OPX_B_HOME .. OPX_B_LOSS`, each 0..5 (`opx_backstory_option`) |
| `interests` | the profile's u16 (`OPX_I(n)` bits) |
| `cleared` | the 24 bit contract mask: bit `arena * 3 + side` |
| `last_arena`, `last_side`, `last_result` | the last mission (0 none, 1 won, 2 lost) |
| `global` | the global flag word; its low 16 bits are `OCT_F_FIRST_REVIVE ..` (`OCT_F_*` minus 16) |
| `bot_flags[21]` | 16 flags a bot |
| `affinity[21]` | the affinity bytes |
| `walkin[21]` | 1 for a field recruit |

## 4. The run: affinity and the bots' own lines

`oaf_run_t run; oaf_run_begin(&run, mem.interests, bot_interests);` at the run's start (`bot_interests[b] = opx_people[b].interests`), then: `oaf_wave_won(&run, mask_of_roster_ids_in_the_match)` when a wave clears, `oaf_revived(&run, roster_id)` when a revive ends (either way), `oaf_player_hit(&run, target_id, t)` and `oaf_bot_kill(&run, roster_id, target_id, t)` for the tag-team, `oaf_chat_topic` as above, `oaf_last_stand(&run, id, affinity)` when the player goes down (BONDED only, once a run). At the report: for each bot `mem.affinity[b] = oaf_commit(&run, b, mem.affinity[b], mem.walkin[b])`, the score gets `oaf_tag_score(&run, b, old_affinity)`, and `oaf_tier_up(old, new)` names a tier reached ("KILN IS NOW TRUSTED").

The bots' lines in a mission: where `ffc_pick(c, slot, situation)` takes a line from `ffb_say[slot]`, a bot whose roster id is 3 or more takes it from the image instead:

```c
const char *line = oct_event_line(&lines, &mission_state, &mem, roster_id, -1, situation, buf, sizeof(buf));   /* a walk-in: roster_id -1 and its voice (opx_archetype_voice[archetype]) */
if (!line) { /* nothing for this one: ffb_say as today */ }
```

Roster ids 0 to 2 (REEF, KILN, QUILL) keep `ffb_say` for the situations (they have more and richer lines of their own). The hook needs the slot -> roster id map (d2's indirection) and `ffc_t` to carry `const oct_img_t *` or a function pointer so `firefight_chat.h` stays portable; `ffc_subst` already leaves "the Chief" alone, so the lines may mention him.

## 5. The story: briefings, debriefs, reports, the ending

```c
size_t sn;
void *story_data = outpost_file_load("outpost_story.bin", &sn);
ost_img_t story;
ost_open(&story, story_data, sn);
```

* **CONTRACT page, before START:** `const char *b[3]; ost_brief(&story, arena, b)` -> 3 lines of 38 characters (`FFC_PANEL_W - 12` wide at most).
* **A contract is cleared for the first time** (mask `before` -> `after`): `unsigned ids[2]; int n = ost_opened_by(before, after, ids);` gives the documents that just opened (the contract's report, and `OST_DOC_ENDING` when it is contract 27, THE LAST RUN). On the report screen: `ost_debrief(&story, arena, side, d)` -> 2 lines of 38 characters. The reward entry's lines (`ocx_sim_unlock`, src/outpost_codex.h) follow on the first clear of contract 27.
* **Reading a document** (a menu row per unlocked document, ids 0..25 = bits of the reader's read mask): `static ost_doc_t doc; ost_load_doc(&story, id, &doc); if (ost_doc_unlocked(&doc, mem.cleared)) { const int finished = outpost_reader_play_doc(&doc.doc, tag, female, music_volume); ... }` and `outpost_reader_reward(&read_mask, id, finished)` gives the first-read points. From main.c that is `level_outpost_reader_doc(&video, &doc.doc, tag, female, music_volume)` (it sets the video up and back like `level_outpost_reader`, which stays for the table in `outpost_intro_text.c`). `doc` must stay alive until the call returns.
* **The opening** is document 0 of the file, line for line the table in `outpost_intro_text.c` (a test pins them equal); `outpost_intro_play` still plays the table, so nothing changes until the table is dropped for `ost_load_doc(&story, OST_DOC_OPENING, &doc)` (then the scroll's timeline uses `doc.doc`; the speed formula takes a document).
* Free `story_data` when the page closes.

## 6. What d2 can rely on

* every function above is `static inline` in a portable header (`outpost_chat.h`, `outpost_affinity.h`, `outpost_story.h`, `outpost_codex.h`, `outpost_persona.h`) except `outpost_file_load` (src/outpost_files.c), `outpost_reader_play_doc` (src/outpost_intro_play.c) and `level_outpost_reader_doc` (src/level.c);
* a missing file is a silent page, never a crash: the open calls return 0, and `oct_reply` falls back to the dots;
* the texts are ASCII only, upper or mixed case as written; the backstory words (`oct_phrase`) are lower case and sit inside a sentence;
* the sources of the three files are text: a line to change is a line in `tools/assets/outpost_*/*.txt`, then `python tests/test_outpost_chat.py` and `python tests/test_outpost_story.py`.
