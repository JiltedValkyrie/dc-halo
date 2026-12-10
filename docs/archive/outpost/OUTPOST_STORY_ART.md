# OUTPOST story art: image prompts

**Status (2026-10-27): engine side done, not booted.** She makes the pictures in her own image tool; the game shows whichever ones exist.

- **Where they show:** OPEN-1 to OPEN-8 in the opening (the scene after PROFILE, and the opening read again from the CODEX ARCHIVE): each picture comes up when its section heading reaches the middle of the text band (the second picture of a section at its middle). Cnn behind contract n's BRIEFING page and behind its report in the reader. END-1 to END-8 in THE LONG WATCH, the same way as the opening. The debrief has no screen of its own (the run ends on the CARNAGE REPORT), so it has no picture.
- **How it looks:** the picture covers the screen at 72 % brightness over the stars, the page's text column and its scrim stay on top. It eases from the start to the end of its **Pan** line in 25 s and back, for as long as the page is open. The next picture fades in over 1.5 s. A page whose picture is missing looks exactly as before.
- **Size:** each picture is centre-cropped to 16:9, then squeezed into one 512 x 512 RGB565 VQ texture (no mipmaps, no letterbox: every texel is picture). The game draws a 4:3 window in the picture's own proportions, which undoes the squeeze. 67,584 bytes each on the disc and in video memory. All 43 pictures make a 2.77 MiB pack (1,420 sectors) on **both** discs; disc 2 then still fits under the 3 % margin. The reader and the opening hold two pictures in video memory (the one on screen and the next), the briefing one. The briefing loads its picture only while the menu keeps 256 KB free after it.
- **Adding pictures:** drop them into `docs/images/outpost/`, named by their code (`OPEN-3.png`, `C12.jpg`, `END-8.png`; PNG wins when a code has both), run `python tools/assets/story_art.py` (writes `assets_build/story_art.pak`; `--preview DIR` saves each picture's start and end screen), then stage again (`build_map.py --stage`, then `tools/stage_discs.py`). Engine: `src/outpost_story_art.h`, `.c`, `_dc.c`. Tests: `tests/test_story_art.py`.

The OUTPOST story scrolls get pictures the way the credits roll does: a picture fills the screen and slowly pans or zooms while the story text scrolls over it.

| Where | Pictures | IDs |
|---|---|---|
| Opening (document 0) | 8 | OPEN-1 to OPEN-8 |
| Each contract: one picture for its brief, debrief and report | 27 | C01 to C27 |
| Ending, THE LONG WATCH (document 29) | 8 | END-1 to END-8 |
| Character reference sheets (for consistency, not shown in game) | 27 | SHEET ... |

THE CONTRACTS (document 28) and THE DEEPER DEBRIS (document 30) have no pictures of their own in this plan.

## How to use these prompts

- **Make every scene 16:9 landscape.** In game it is downscaled to at most 512 x 512 (compressed), and a 4:3 window pans across it. So each scene keeps one focal subject on one side, big shapes, a strong silhouette, and a calm, darker centre where the text scrolls.
- **Paste each prompt as it is.** Every scene prompt already ends with the shared style words below.
- **Put the negative prompt in your tool's negative field,** if it has one.
- **Make the character sheets first.** If your tool takes reference images or keeps characters consistent, use the sheets so the same people and enemies look alike in every scene.
- **Halo names in parentheses.** Each prompt keeps its generic wording and adds the Halo term in parentheses right after it, for example "shattered colossal ring-world (Installation 04, the broken Halo ring)" or "bulky powered combat armour (Spartan MJOLNIR armour)". If your image tool blocks or mangles franchise names, delete the parentheses and what is in them: the generic wording before each one still works on its own.
- **Faces:** the story cards rarely describe faces, so most sheets keep the helmet on and say "add face details here if you want them".
- **{TAG}** in a quote is the player's callsign.

Negative prompt:
```
text, letters, words, captions, signs, watermark, signature, logo, UI, HUD, border, frame, gore, blood spray, extra limbs, deformed hands, cartoon, anime, oversaturated colours, lens flare
```

Style words at the end of every scene prompt:
```
painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

Style words at the end of every character sheet:
```
character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

## Opening

### OPEN-1 The ring above the gas giant (section: BASIS, 2554)
- **Shows:** the broken ring arcs over the gas giant, debris trailing down like rain.
- **From the text:** "It ended on a world older / than humanity" and "still circles the gas giant / and falls on Basis like rain."
- **Pan:** slow zoom out; the largest ring arc sits on the left third, the right side thins to quiet banded cloud.

**Prompt:**
```
A vast banded ochre-and-cream gas giant (Threshold) fills the lower frame, and one huge drifting arc of a shattered colossal ring-world (Installation 04, the broken Halo ring) curves across the left third, its inner face still carrying grassland, water and cloud, now broken into floating fragments. A few long glowing trails of debris fall from the arc toward the cloud tops like slow rain. The right two thirds stay calm: smooth banded cloud and dark space, a dim empty centre band. Silent, enormous, grieving, no ships. Cold slate light on the arc, a thin warm amber rim on the cloud edge. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### OPEN-2 The empty chair (section: BASIS, 2554)
- **Shows:** a dim command room with a lit map table and one empty chair, one officer seen from behind.
- **From the text:** "The Master Chief is listed / missing in action. / Some at Command do not believe / it. They say so quietly."
- **Pan:** left to right; the empty chair and glowing table sit on the right third, a lone officer's dark silhouette on the left.

**Prompt:**
```
A dim command room on a long battered gunmetal-grey warship (a UNSC warship), cramped industrial walls with exposed pipes. On the right third, a bolted metal table with a pale blue holographic map glowing above it and one plain empty chair pulled back beside it, the brightest shape in the frame. On the left, a single soldier (a UNSC Marine officer) in olive drab fatigues, a grey ballistic vest and an open-face helmet stands in dark silhouette, seen from behind, head bowed. The centre is dark and still. Emergency amber lighting, one cold blue glow, quiet disbelief, understated grief, no face visible. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### OPEN-3 Remnant cruiser in the debris (section: THE PEACE IS NOT QUIET)
- **Shows:** a sleek purple alien cruiser tethered to a drifting ring fragment, one tall warrior silhouetted in the foreground.
- **From the text:** "All of them want ships, / and anything the ring left."
- **Pan:** right to left; the cruiser fills the right third, the left side is open dark space with one fragment.

**Prompt:**
```
A sleek purple alien cruiser (a Covenant remnant cruiser) hull with curved organic shapes and violet light fills the right third of the frame, tethered by glowing violet cables to a drifting slab of silver-grey ring wreckage (a fragment of Halo). In the lower left foreground, one tall armoured reptilian warrior (a Covenant Elite) with split mandibles and glossy purple-blue armour stands in dark silhouette on a hull gantry, holding a glowing violet plasma tool (a Covenant plasma rifle), seen from behind. The rest is dark open space, the centre band dark and quiet. Violet glow against cold slate shadow, a restless uneasy peace. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### OPEN-4 What the ring left (section: THE PEACE IS NOT QUIET)
- **Shows:** a ruined doorway of alien architecture in fog, with a swollen growth and one misshapen silhouette beyond it.
- **From the text:** "The ring left more than rubble. / Some of the Flood survived it."
- **Pan:** slow zoom in; the growth and silhouette sit in the left third, the right fades into grey fog and an empty ruined wall.

**Prompt:**
```
A colossal angular doorway of silver-grey alien architecture (Forerunner architecture) with thin blue light lines, half-choked in drifting grey fog. On the left third, a parasitic pale-tan fungal infection (the Flood): a cluster of swollen fleshy growths with hanging tendrils clinging to the wall, and one misshapen standing silhouette (a Flood combat form) barely visible in the haze beyond. The right two thirds continue as empty fog and a plain silver wall with fading blue lines, the centre band dark and calm. Dread through shape and shadow only, cold blue-grey light with a sickly tan glow on the growths. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### OPEN-5 Will you go on (section: WHO CAN GO)
- **Shows:** one adult volunteer in plain fatigues stepping toward a lit rack of powered armour in a dim corridor.
- **From the text:** "Each volunteer is asked / one question: will you go on?"
- **Pan:** left to right; the volunteer and the lit armour rack sit on the right third, the dim corridor recedes on the left.

**Prompt:**
```
A cramped industrial corridor on a long battered gunmetal-grey warship (a UNSC warship), exposed pipes, mostly in shadow on the left. On the right third, a lit armour bay under a warm amber work light holds a single rack of bulky powered combat armour (Spartan MJOLNIR Mark V armour) with a smooth rounded helmet and a mirrored amber visor, matte plates. A lone adult volunteer (a Spartan recruit) in plain olive drab fatigues and a grey ballistic vest stands before it in dark silhouette, seen from behind, one step forward, hands at their sides. The centre is dark. Working-class, dutiful, quiet resolve, no face visible. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### OPEN-6 Told in mess halls (section: THE LEGEND)
- **Shows:** three armoured volunteers round a bolted table, one telling a story with a raised hand, an empty bench seat beside them.
- **From the text:** "Others only heard it told, / and told again, in mess halls."
- **Pan:** right to left; the table group sits on the left third, the right continues as a dim empty mess hall with a warm lit serving hatch.

**Prompt:**
```
A mess hall inside a long battered gunmetal-grey warship (a UNSC warship), emergency amber lighting, exposed pipes. On the left third, three volunteers in bulky powered combat armour (Spartan MJOLNIR armour) with smooth rounded helmets and mirrored amber visors, matte plates, colour-coded shoulder bands, sit close round a bolted table, leaning in as one gestures with a raised hand, telling a story. One bench seat beside them stays empty. The right two thirds continue as a quiet dim hall with one warmly lit serving hatch, the centre band dark. Intimate, tired, reverent, understated. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### OPEN-7 The sealed section (section: FORWARD OUTPOST)
- **Shows:** the derelict refit platform at the edge of the debris, one sealed section lit.
- **From the text:** "Its hull is open to the vacuum / in three places and sealed / in one. That one is enough."
- **Pan:** slow zoom in; the platform sits on the left third with its lit portholes, the right is open sky with one ring arc.

**Prompt:**
```
A derelict orbital refit platform (the Forward Outpost) of grey industrial trusses and hull plates, three sections open to vacuum with torn plating, one sealed section with lit portholes glowing warm amber, sits as a dark silhouette on the left third of the frame. Behind and to the right hangs a vast banded ochre-and-cream gas giant (Threshold) with one drifting arc of a shattered colossal ring-world (Installation 04, the broken Halo ring), its inner face still carrying grassland, water and cloud, now broken into floating fragments. The centre is calm dark space, lonely and quiet. Amber window light, cold slate hull, a place worth holding. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### OPEN-8 Reef at the lock (section: THE NEW RECRUIT)
- **Shows:** Reef meets a new volunteer at a lock, measuring them with a look.
- **From the text:** "A sergeant meets you at the lock." and "She looks you over once. / Not unkind. Measuring."
- **Pan:** left to right; Reef sits on the right third in warm light, the volunteer enters from the dark left.

**Prompt:**
```
Inside a cold airlock corridor of a grey industrial platform (the Forward Outpost), a bolted hatch open, warm amber work light. On the right third stands a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, blue shoulder band, rifle slung, steady, watchful, a dent in her open-face helmet, her expression calm and measuring. From the dark left, a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, steps through the hatch in silhouette. A dark plain metal wall fills the centre. Quiet, working-class, welcome without ceremony. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

## Contracts 1 to 14 (disc 1, Covenant)

### C01 MESS HALL
- **Shows:** A broad veteran sits alone at the cracked bench of a bolted-down mess table, hand on his clay charm, while one small scavenger stands at the torn galley wall.
- **From the text:** "THE TABLES ARE STILL BOLTED DOWN. THE TRAYS ARE NOT." / "Somebody's name is still scratched by the hatch."
- **Pan:** Slow zoom in; subject (the veteran at the table) on the right third, the scavenger and torn wall quietly on the left.

**Prompt:**
```
A broad armoured veteran (Kiln, a Spartan veteran) in his forties, red shoulder band, a small lopsided clay charm hanging from his chest plate, sits heavily at a bolted-down mess table, one gloved hand resting on the charm, head turned toward a hatch frame with a deep scratched mark beside it. He is a strong dark silhouette against a pool of warm amber light. On the far left, one small hunched alien worker (a Covenant Grunt) with a breathing mask pulls wire out of a torn galley wall, soft and out of focus. A long battered gunmetal-grey warship (the Pillar of Autumn), cramped industrial corridors, exposed pipes, a few loose metal trays on the floor. Dim, heavy, grief held back. Large dark calm centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C02 LIFEBOAT BAY
- **Shows:** A young scout kneels writing in a paper logbook beside one huge empty pod cradle, the bay behind her dark and bare.
- **From the text:** "The pod cradles are empty, every one. They went. The crew got off this ship."
- **Pan:** Slow zoom out; subject (the scout) on the left third, the empty cradle frames running right into the dark.

**Prompt:**
```
A young armoured scout (Quill, a Spartan scout) in her twenties, white shoulder band, a worn paper logbook in her gloved hand, kneels on the left, helmet tilted down toward the page, a clear bright silhouette against a dark wall. Beside her, one huge empty pod cradle: a bold open steel frame with severed clamps and a dark hollow where an escape pod (a UNSC Bumblebee lifeboat) once sat. The bay continues to the right as a few more empty frames fading into darkness. A battered gunmetal-grey warship (the Pillar of Autumn), exposed pipes, one strip of warm emergency amber light. Quiet, hopeful grief: the crew got off. Dark calm centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C03 CRASH SITE
- **Shows:** An engineer sits in the open hatch of a scorched lifeboat on a grassy ledge, a beacon lamp glowing faintly in her lap, under a sky where the ring arches overhead.
- **From the text:** "The lifeboat's beacon still had a trickle in it. Two years of trickle." / "The sky bends the wrong way."
- **Pan:** Left to right; subject (the lifeboat and engineer) on the left third, the grassy ledge and arching sky continuing right.

**Prompt:**
```
A scorched human escape pod (a UNSC Bumblebee lifeboat) half-buried in rock and grass on a ledge, its hatch open, a lone armoured engineer (Tallow, a Spartan engineer) sitting in the hatch with a tool kit open on her knees and a small beacon lamp glowing faintly warm amber in her hands. The dark pod and the small warm light are the focus. On the right, a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, stands guard on the ledge, a calm silhouette. Grassy cliffs, grey rock and a pale sky with the far side of the ring (Installation 04, Halo) arching overhead. The ground too even, the sky bending the wrong way, a strange quiet. Darker calm grassy middle. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C04 THE CLIFFSIDE
- **Shows:** An old marksman sits on the step of an angular alien fort at the cliff edge, a small photograph propped beside him, a long rifle across his knees.
- **From the text:** "I left the photo on the fort step for an hour. Then I took it back. It is not done yet."
- **Pan:** Right to left; subject (the marksman and the fort step) on the right third, the empty cliff and sky receding left.

**Prompt:**
```
An older marksman (Mothball, a UNSC Marine marksman), a soldier in olive drab fatigues, grey ballistic vest and open-face helmet, sits on the stone step of a colossal angular alien fort (a Forerunner structure) of silver-grey metal, a long rifle (a UNSC SRS99 sniper rifle) across his knees, a small pale photograph propped on the step beside him, a bright small shape against the dark step. The big dark fort wall fills the right side behind him. On the left, an open sweep of grassy cliff and grey rock falling away under a sky with the far side of the ring (Installation 04, Halo) arching overhead, empty and quiet. A man who survived here once, sitting very still. Calm dark middle. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C05 THE RUBBLE
- **Shows:** A sergeant stands beside a scorched lifeboat wedged in fallen stone, one hand resting on its hull, orange cutting sparks at its side.
- **From the text:** "A lifeboat is a good little hull. This one hit the stone at a bad angle and still kept its seats in. Somebody walked out of it. I hope."
- **Pan:** Slow zoom in; subject (the lifeboat and sergeant) on the right third, the rubble slope on the left.

**Prompt:**
```
A scorched human escape pod (a UNSC Bumblebee lifeboat) wedged at a bad angle among big fallen grey stone blocks, its seats visible through a torn side, a bright orange shower of cutting sparks at its tail. Beside it stands a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, blue shoulder band, rifle slung, steady, watchful, one hand resting on the hull as if checking an old friend; her dark silhouette stands out against the pale pod. On the left, a plain rubble slope of broken grey stone under a sky with the far side of the ring (Installation 04, Halo) arching overhead, quiet and empty. Practical, tender, a rigger's pride. Darker calm middle. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C06 WAR GAMES 1
- **Shows:** A simulation of a curved purple alien warship deck: the sergeant raises a hand for another run while one tall flickering simulated warrior forms at the end of the corridor.
- **From the text:** "Purple walls. Curved, like the inside of a shell." / "Reef said: "Again." We did."
- **Pan:** Left to right; subject (the sergeant and volunteer) on the left third, the curved corridor and the flickering warrior stretching right.

**Prompt:**
```
A training simulation: the curved interior of a sleek purple alien warship (the Midship map, a Covenant ship) deck, walls bending like the inside of a shell, violet light strips, rendered with faint holographic blue scan lines and a wireframe horizon that fades into a grid. On the left, a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, blue shoulder band, rifle slung, steady, watchful, raises one hand, signalling the squad to run it again, beside a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates; both are dark solid silhouettes. Far down the corridor on the right, one tall armoured alien warrior (a Covenant Elite) with glossy purple-blue armour flickers half-formed, outlined in pale blue wireframe. Cold, rehearsed, a little eerie. Dark calm centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C07 GRAV LIFT FIELD
- **Shows:** A huge purple alien cruiser hangs motionless over a grey-green field, a pale vertical beam of light lifting from its belly, while one young recruit and the volunteer crouch behind a rock.
- **From the text:** "It hung there like a cloud that had made up its mind, and a purple light came out of its belly with soldiers in it."
- **Pan:** Slow zoom out; subject (the cruiser and its beam) on the left third, the two crouching figures and rock on the right.

**Prompt:**
```
A sleek purple alien cruiser (the Covenant ship Truth and Reconciliation) hull, curved organic shapes, violet light, hanging motionless and enormous in the upper left of a wide grey-green field, a single pale vertical beam of light (a Covenant gravity lift) lifting from its belly down to the ground, a bold dark shape against a lighter sky with a vast banded ochre-and-cream gas giant (Threshold) glowing behind. On the right foreground, a young armoured recruit (Spud, a Spartan recruit) in plain kit, helmet slightly too big, crouches beside a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, both behind one big grey rock. Huge, quiet, ominous scale. Calm, darker band of field in the centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C08 SHUTTLE BAY
- **Shows:** In the dim hangar of a crashed alien cruiser, a loud gunner at a rail faces a pair of enormous welded-shut inner doors with a dull glow seeping at their base, and for once he is quiet.
- **From the text:** "After, the welders went to the inner doors. Then it got quiet. Then something on the other side knocked. Twice." / "I did not shout. First time."
- **Pan:** Right to left; subject (the welded doors) on the right third, the gunner at the rail on the left.

**Prompt:**
```
The vast dim hangar of a crashed alien cruiser (the Truth and Reconciliation), curved violet-dark walls. On the right, a pair of enormous welded-shut inner doors, a big dark rectangle with bright fresh weld seams, a faint dull glow seeping from the base, a stillness around them. On the left, a stocky armoured gunner (Holler, a Spartan gunner) standing silent at a railing beside a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, both dark silhouettes facing the doors, the gunner's mouth closed for once. The dim hangar floor between them is empty. Dark calm centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C09 LANDFALL
- **Shows:** A rifleman lies on dark beach rocks over a flat windless sea, a pale haze on the horizon and only stars above it where the ring should go on.
- **From the text:** "The ring's sea is wrong. No wind on it. It lies flat as a plate out to the haze. Over the haze, where the ring should go on, there are only stars."
- **Pan:** Left to right; subject (the rifleman on the rocks) on the left third, the flat sea and starry sky continuing right.

**Prompt:**
```
A lean armoured rifleman (Flint, a Spartan marksman) in olive plates lies prone on dark beach rocks on the left, long rifle (a UNSC SRS99 sniper rifle) steady, a bold dark silhouette. Stretching right, a perfectly flat still sea like a pale plate, a bright band of haze on the horizon, and above the haze only a dark sky of stars where the ring (Halo) should go on. A vast banded ochre-and-cream gas giant (Threshold) low on the horizon. One faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, small on the waterline in the middle distance. Silent, patient, lonely. Calm dark centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C10 HIGH GROUND
- **Shows:** A lean runner finally stands still at the cliff edge of a rock shelf with her back to us, looking out over the island, the flat sea and the bend of what is left of the ring.
- **From the text:** "From the top you can see the whole island and the flat sea and the bend of what is left. I stood still for that. Once."
- **Pan:** Slow zoom in; subject (the runner at the edge) on the right third, the island and sea view on the left.

**Prompt:**
```
A young lean armoured runner (Sloe, a Spartan runner) in light plates, a smooth helmet and a colour-coded shoulder band, standing at last perfectly still at a cliff edge with her back to the viewer, a clear dark silhouette on the right against a pale sky. Beyond her, a wide quiet view: a small island (the Silent Cartographer island), a flat windless sea, and one big drifting arc of a shattered colossal ring-world (Installation 04, the broken Halo ring), its inner face still carrying grassland, water and cloud, over a vast banded ochre-and-cream gas giant (Threshold). Rock shelf in the foreground, dark and plain. Quiet wonder after hard running. Dark calm centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C11 SECURITY CENTRE
- **Shows:** Deep in a dim alien chamber, a medic kneels beside a huddled survey team while the great door opens behind, throwing a shaft of light and the silhouettes of a volunteer and a sergeant.
- **From the text:** "Four days in the override room. Then the door opened and it was {TAG}, and a sergeant humming, and the noise of ten waves."
- **Pan:** Left to right; subject (the medic and the huddled team) on the right third, the opening door and light shaft on the left.

**Prompt:**
```
A dim silver-grey underground chamber of colossal angular alien architecture (Forerunner architecture), sharp monolithic geometry, one pale blue light line on the wall. On the right, an armoured field medic (Paper, a Spartan medic) kneels beside a small huddle of three survey team members in plain grey suits, medic's face turned down in shadow, a notebook open on one knee. On the left, a great door has just slid open, throwing a single cold bright shaft of light across the floor, with two dark silhouettes in it: a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, and a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, rifle slung. Four days of waiting ended. Dark calm middle. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C12 BRIDGE CANYON
- **Shows:** In a white snow canyon under straight silver bridges, a driver's boots fly out from under them on the ice mid-fight.
- **From the text:** "The canyon is cold and white and the bridges hang over it like somebody drew them with a ruler." / "I called it a bump. It was a bump. A big one."
- **Pan:** Right to left; subject (the sliding driver) on the right third, the canyon and bridges receding left.

**Prompt:**
```
A cold white snow canyon, steep grey walls, crossed overhead by two straight silver-grey alien bridges (Forerunner bridges) with a few thin lights still burning, like lines drawn with a ruler. On the right foreground, a young armoured driver (Torque, a Spartan driver) in plain plates and helmet, boots flying out from under them on the ice, arms thrown wide, mid-slide in a spray of snow, a bold dark silhouette against bright snow, undignified but determined. On the left, the long empty canyon fades into overcast ochre-grey haze, with one faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, holding a bridge end. Dry humour in a hard place. Calm dark centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C13 CONTROL ROOM APPROACH
- **Shows:** A heavy trooper and the volunteer stand shoulder to shoulder at the foot of long ramps that climb to a welded-shut door marked with one white chalk stroke.
- **From the text:** "Some doors you leave shut." / "THE DOOR IS WELDED. THE PLACE IS CHALKED WHITE."
- **Pan:** Slow zoom out; subject (the two defenders) on the left third, the ramps and welded door high on the right.

**Prompt:**
```
Two dark armoured figures stand shoulder to shoulder on the left, planted wide-legged and not an inch back: a hard-set trooper (Nails, an ODST veteran) in dark plates and helmet with a short shotgun (a UNSC M90 shotgun), and a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates. On the right, broad pale ramps of colossal angular alien architecture (Forerunner architecture) in silver-grey metal climb to one huge sealed door at the top, bright weld seams across it and a single bold white chalk stroke on the plate beside it (a mark, not writing). The snow-white canyon below is empty and quiet, the held line behind them. Hold the line. Dark calm centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C14 WAR GAMES 2
- **Shows:** A training simulation of an old wind power station on a sunlit Earth beach: a young scout stands on the sand looking at the sea, a pale violet bolt striking beside hardware boot.
- **From the text:** "It has a sea that moves and a wheel that turns in the wind, and the sky is the right way up. I stood on the sand too long and got shot. Fake shot. It still stung."
- **Pan:** Left to right; subject (the scout on the sand) on the left third, the turbine wheel and sea continuing right.

**Prompt:**
```
A training simulation: a pale sandy beach on Earth, one huge white turbine wheel (the Zanzibar map's wind turbine) turning slowly against a soft sky the right way up, a moving sea breaking in long waves, all rendered with faint holographic blue scan lines and a wireframe horizon where the far shore dissolves into a grid. On the left, a young armoured scout (Quill, a Spartan scout) in her twenties, white shoulder band, a worn paper logbook held against her chest, a dark silhouette on bright sand, looking up at the sea, startled as a single pale violet bolt (a Covenant plasma bolt) strikes the sand near her boot. The wheel and sea fill the right, calm and bright. Wonder, then a sting. Calm dark centre. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

## Character sheets (disc 1)

## Contracts 15 to 27 (disc 2, the infection and QUARANTINE)

### C15 THE SWAMP
- **Shows:** Quill, logbook in hand, stands on the one dry hump of a fog-bound marsh beside the volunteer while low infected shapes slip out of the reeds.
- **From the text:** "Wave three. They came out of the reeds, low and fast, in fog." "{TAG} kept to the dry ground and pulled me back onto it twice."
- **Pan:** Slow pan left to right; the scout and volunteer sit at the left third, the reeds and a looming grey structure fill the quieter right.

**Prompt:**
```
Wide 16:9 painting, subject on the left third: a young armoured scout (Quill, a Spartan scout) in her twenties, white shoulder band, a worn paper logbook in her gloved hand, standing on a small dry hump of earth beside a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, who steadies her with one hand. To the right, black shallow water and, in thick fog, three low misshapen pale-tan silhouettes (Flood combat forms) with swollen growths slipping out of the reeds, only dim shapes. Setting: a dark swamp of giant grey-trunked trees, mist, shallow black water, an angular grey structure (a Forerunner facility) looming in fog far to the right. The middle is plain dark fog; one amber lamp glows on her shoulder. Mood: dread held steady, a small dry place in a drowned world. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C16 THE FACILITY YARD
- **Shows:** A cook of the survey team sits in the fork of a giant swamp tree, pack beside him, while pale-tan growth pours from a stone doorway below and silver drones hang in the branches without firing.
- **From the text:** "Three days in a tree. That is not a figure of speech." "There were floating machines in the trees. They watched us. They watched the Flood. They did nothing."
- **Pan:** Slow zoom out; the tree and sitter at the left third, the yard and doorway at the right.

**Prompt:**
```
Wide 16:9 painting, subject on the left third: a lone figure (Biscuit, a UNSC Marine cook) in olive drab fatigues and an open-face helmet sitting in the fork of an enormous grey-trunked tree, a small pack beside him, seen from behind, face turned away, a strong dark silhouette against pale mist. Right: an angular grey doorway (a Forerunner doorway) in stone, from which spills a parasitic pale-tan fungal infection (the Flood): swollen fleshy growths, tendrils, small bulbous spore-crawlers (Flood infection forms), misshapen silhouettes (Flood combat forms) in fog. Two floating silver-grey drone machines (Forerunner Sentinels) with a single blue lens hover motionless in the branches. Setting: a swamp yard where black water meets angular grey stone, noon light filtered grey, the middle plain mist. Mood: stillness, being watched, endurance. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C17 THE STACKS
- **Shows:** A scout sets a small amber lamp on a ledge corner in a tall dark archive shaft, beside a volunteer, while pale growth stirs in the dark galleries.
- **From the text:** "I put a lamp at every corner." "The lights sleep until you walk past. Then they wake. Then the Flood wakes too."
- **Pan:** Slow zoom in toward the lamp-lit corner; subject at the right third, the dark shaft falling away to the left.

**Prompt:**
```
Wide 16:9 painting, subject on the right third: a slight scout (Lantern, a Spartan scout) in bulky powered combat armour (Spartan MJOLNIR armour) with a mirrored amber visor kneeling to set a glowing amber lamp on a ledge corner, next to a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates standing guard with a rifle. One more small lamp glows further along the gallery. Setting: endless tall shafts and stacked galleries of grey alien metal (the Forerunner Library), faint blue light lines waking far above. On the left, in the dark, pale-tan fungal growth (the Flood) on the walls and one indistinct misshapen silhouette (a Flood combat form). Warm amber pool against cold blue-black; the centre is a calm dark void. Mood: fear of the dark, answered by small steady lights. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C18 INDEX VAULT
- **Shows:** A medic kneels low on a narrow ledge round a bottomless shaft, tending a downed marine, while a volunteer holds the lip of the drop.
- **From the text:** "Down meant the edge. I kept low and kept talking." "Twice the Flood went over the side. I did not watch them go. I watched my patient."
- **Pan:** Slow pan right to left; medic and patient at the right third, the great dark shaft opening to the left.

**Prompt:**
```
Wide 16:9 painting, subject on the right third: a medic (Salve, a Spartan medic) in bulky powered combat armour (Spartan MJOLNIR armour) with a mirrored amber visor, kneeling very low on a narrow ledge beside a marine (a UNSC Marine) in olive drab fatigues lying still and tended gently; a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates stands at the lip of the drop with rifle raised. Setting: the top floor of colossal angular alien architecture (the Library's Index chamber), grey alien metal with faint blue light lines, a ledge round an open shaft. Left and centre, the shaft is one huge black circular void; two small pale-tan silhouettes (Flood combat forms) tumble at its edge. One warm amber medical lamp on the ledge, cold blue glow below. Mood: held breath, care at a dangerous edge. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C19 WAR GAMES 3
- **Shows:** A volunteer stands where a bare grey training room dissolves into a snowfield facility drawn in holographic blue scan lines, with translucent infected silhouettes in the distance.
- **From the text:** "You step into a grey room, and the room turns into snow." "The Flood in it are light and numbers."
- **Pan:** Slow zoom in; the volunteer at the left third, still half in the grey room, the dissolving snow facility to the right.

**Prompt:**
```
Wide 16:9 painting, a training simulation: left third, a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates stands on a plain grey room floor with one boot already in snow. The grey room dissolves toward the right into a snowfield beside a snow-covered angular alien facility (the Lockout map) of silver-grey metal, the same kind of place rendered with faint holographic blue scan lines and a wireframe horizon. Far right, a few translucent blue-tinted pale-tan silhouettes of a parasitic infection (the Flood) crawl across the snow, light and numbers, not solid. The centre is a calm dark blue-grey fade between the two worlds. Mood: unreal, cold, clean, a drill. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C20 ICEFALL
- **Shows:** A small, fast scout sprints along blue ice holding a flare high, a line of flares marking the canyon floor behind her, as drones fire thin beams across the snow.
- **From the text:** "I ran a line of flares along the ice, so the drop knew where the ground was." "The Flood from the dark, the remnant from the sky, and the floating guards shooting all of us with that thin beam."
- **Pan:** Slow pan left to right; the runner and first flares at the left third, the clash opening on the right.

**Prompt:**
```
Wide 16:9 painting, subject on the left third: a small light figure (Junebug, a UNSC Marine runner) in olive drab fatigues and an open-face helmet sprinting along pale blue ice, one hand holding a red-amber flare high; a line of flare points runs away down the canyon floor. Setting: a snowfield in a canyon of grey cliffs, pale blue ice, blowing snow. Right, quieter: floating silver-grey drone machines (Forerunner Sentinels) with a single blue lens, thin orange cutting beams hover over the snow, firing at pale-tan growths (the Flood) rising from a dark crevasse. Cold bright haze; the centre stays pale and calm. Mood: three sides at once, one runner holding a road. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C21 WHITEOUT
- **Shows:** A heavy-kit demolitions sergeant braces behind a rock and fires a launcher across a wide snow bowl scorched black, where a landed alien craft and an infected tide fight each other.
- **From the text:** "I disagreed with a rocket. Then with another one." "The snow is black now. I grin."
- **Pan:** Slow zoom out; the launcher figure at the left third, the burnt bowl and its fight at the right.

**Prompt:**
```
Wide 16:9 painting, subject on the left third: an armoured figure (Cinder, an ODST sergeant) in bulky powered combat armour with a mirrored amber visor and shoulder band, braced low behind a rock with a rocket launcher (a UNSC M19 rocket launcher), a thin smoke trail leaving it, a strong dark silhouette against white snow. Setting: a wide bowl of white snow open to a pale sky with large scorched black patches. Right: a glossy purple-blue alien dropship (a Covenant Spirit dropship) stands landed mid-bowl, a pale-tan infection tide (the Flood) pushing toward it from the rim, and a few floating silver-grey drone machines (Forerunner Sentinels) with a blue lens firing thin orange beams at both. Flat white light; the centre is calm snow haze. Mood: grim humour, a three-way argument. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C22 THE GENERATOR
- **Shows:** A demolitions sergeant kneels at the foot of a ramp, charge bag still closed, as a tall column of light dims and the floating guard machines sink to the floor.
- **From the text:** "The light went out. The sentinels went quiet and sank to the floor." "My charges are still in the bag."
- **Pan:** Slow zoom in toward the dimming column; the sergeant at the left third, the column of light at the right.

**Prompt:**
```
Wide 16:9 painting, subject on the left third: a broad armoured figure (Brigand, a Spartan demolitions sergeant) in bulky powered combat armour (Spartan MJOLNIR armour) with a mirrored amber visor, kneeling at the bottom of a long ramp with a closed canvas bag at his knee, a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates standing beside him. Right: one tall column of white-blue light (a Halo pulse generator), fading, with three floating silver-grey drone machines (Forerunner Sentinels), each with one blue lens, settling to the floor round its base, their orange beams out. Setting: colossal angular alien architecture (Forerunner architecture) of silver-grey metal, ramps round a core of light, thin blue light lines going dark. The middle is dim, calm shadow. Mood: relief after a loud fight. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C23 SHUTTLE BAY, FLOODED
- **Shows:** A turret gunner on a mount by the bay doors fires into both attackers at once: infection through burst welded doors on one side, a boarding party on the other.
- **From the text:** "The remnant wanted the ship's drive. The Flood wanted us. They both got the barrel." "I said \"finally\" on the open net. Loud. Sorry."
- **Pan:** Slow pan right to left; gunner and mount at the right third, the burst doors on the left.

**Prompt:**
```
Wide 16:9 painting, subject on the right third: a heavy gun turret (a UNSC machine gun turret) on a steel pedestal with a man (Gantry, a UNSC Marine gunner) in olive drab fatigues and an open-face helmet behind it, barrel levelled across the bay, face turned toward the enemy, strong dark silhouette. Setting: curved purple alien hangar deck (the Truth and Reconciliation's hangar), violet light. Far left, inner doors with melted weld seams burst open and a pale-tan infection (the Flood) of swollen growths spills through; from the gloom beyond the centre, two tall armoured reptilian warriors (Covenant Elites) with split mandibles and glossy purple-blue armour advance with glowing violet plasma tools (Covenant plasma rifles). The middle of the deck is empty violet shadow. Mood: loud, relieved, a post held. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C24 THE CONTROL DECK
- **Shows:** A veteran stands bowed and alone on an empty violet deck, tapping a clay charm at his chest plate, while both foes hold still at the edges of the room.
- **From the text:** "I stood where he died, a minute. I tapped Anja's charm. It held." "Neither took a step on that deck I did not see."
- **Pan:** Slow zoom in on the figure; subject at the left third, the ramps and doors with halted threats at the right.

**Prompt:**
```
Wide 16:9 painting, subject on the left third: a broad armoured veteran (Kiln, a Spartan veteran) in his forties, red shoulder band, a small lopsided clay charm hanging from his chest plate, seen from behind and slightly side-on, head bowed, one gloved hand at the charm, standing on a bare patch of deck lit by a single shaft of violet light. Setting: a high curved room (the Truth and Reconciliation's control room) of purple alien metal and violet light, empty consoles, nothing damaged. Far right, small and dim: pale-tan misshapen silhouettes (Flood combat forms) of an infection holding at the foot of the ramps, and one tall armoured reptilian warrior (a Covenant Elite) standing still at the doors. The centre floor is a wide, quiet, dark purple. Mood: respect, silence, grief understated. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C25 WAR GAMES 4
- **Shows:** A watchful sergeant stands at a path's edge in a simulated indoor garden high in a tower, trees and water channels drawn in holographic blue scan lines.
- **From the text:** "Trees indoors. Water in channels." "Someone rich lived here once. Then it was a park. Now it is a record."
- **Pan:** Slow pan left to right; the sergeant at the left third, the garden and wireframe horizon opening to the right.

**Prompt:**
```
Wide 16:9 painting, a training simulation: a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, blue shoulder band, rifle slung, steady, watchful, standing at a path's edge looking over an indoor garden. Setting: a vast indoor park (the Ivory Tower map) high in a glass-and-steel tower, a few planted trees, narrow water channels, tall windows onto a bright skyline, the same kind of place rendered with faint holographic blue scan lines and a wireframe horizon. In the right-hand foliage, two translucent blue-tinted silhouettes, a pale-tan infection shape (a Flood combat form) and one floating drone (a Forerunner Sentinel) with a single blue lens, none solid. Soft green-blue light; the centre is calm shadowed water. Mood: a peaceful place made for drilling, eerie calm before the wave. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C26 ENGINE ROOM
- **Shows:** A faceless volunteer lifts a hand from a small blank metal plate on a rail in a burnt engine hall, leaving it where it was, beside a great dark hole where the reactors stood.
- **From the text:** "Where the reactors stood there is only a hole." "{TAG} found a plate on a rail with the ship's name on it. We left it where it was."
- **Pan:** Slow zoom out; the volunteer and plate at the left third, the hole in the hall floor at the right.

**Prompt:**
```
Wide 16:9 painting, subject on the left third: a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates, standing by a catwalk rail, one hand just lifted from a small dark metal plate on the rail, its face plain and scuffed, caught by one amber work light. Setting: a long battered gunmetal-grey warship's engine room (the Pillar of Autumn's engine room), a cavernous reactor hall of pipes, catwalks and dead consoles, burnt black. Right of centre, one huge ragged dark hole in the floor where the reactors once stood. Nothing else matters: the hall is quiet, empty and dim. Mood: a war grave, reverence, nothing taken. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### C27 THE LAST RUN
- **Shows:** Four figures stand side by side, seen from behind, at the end of a long service road where a hangar mouth opens to a shattered ring-world sky and an empty fighter cradle.
- **From the text:** "At the end of it there is a hangar." "Everyone says a fighter left from here once, at the very end."
- **Pan:** Slow zoom in toward the hangar mouth; the four at the left third, the open hangar and sky at the right.

**Prompt:**
```
Wide 16:9 painting, subject on the left third: four figures seen from behind, side by side as dark silhouettes: a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, blue shoulder band, rifle slung, steady, watchful; a broad armoured veteran (Kiln, a Spartan veteran) in his forties, red shoulder band, a small lopsided clay charm hanging from his chest plate; a young armoured scout (Quill, a Spartan scout) in her twenties, white shoulder band, a worn paper logbook in her gloved hand; a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates. Before them a long dark service road of a battered gunmetal-grey warship (the Pillar of Autumn) ends at a huge hangar open to space. Right: an empty launch cradle (a Longsword fighter's cradle) on the deck; beyond, a vast banded ochre-and-cream gas giant (Threshold) and drifting arcs of a shattered colossal ring-world (Installation 04, the broken Halo ring), its inner face still carrying grassland, water and cloud, now broken into floating fragments. Soft light from the planet; the centre is calm dark corridor. Mood: the end of a long road, quiet pride. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

## Ending: THE LONG WATCH

### END-1 The Maw sealed (section: THE LONG WATCH)
- **Shows:** the burnt stern shell of an old warship with its engine hall sealed by a fresh weld, one volunteer standing small before it.
- **From the text:** "The Maw is sealed. / Nobody cheered for long."
- **Pan:** slow zoom out; the sealed bulkhead on the right third, one armoured figure on the left, smoke drifting across.

**Prompt:**
```
The charred stern shell of a long battered gunmetal-grey warship (the Pillar of Autumn) fused into silver-grey alien ring wreckage (Halo ring debris), its great engine hall closed by a freshly welded bulkhead on the right third, thin smoke drifting. On the left, one volunteer in bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, stands small and silent in dark silhouette, head lowered, one hand resting on the weld. The centre is dark smoke and shadow. Weary, respectful, a war grave closed, cold slate light with a warm amber glow at the weld seam. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### END-2 Lamps and tapes (section: WHAT HELD)
- **Shows:** three survey soldiers with hand lamps walking a ledge across a quiet held site.
- **From the text:** "They walked them with lamps and / tapes and counted what was / left."
- **Pan:** left to right; the three sit on the left third along a ledge, the long empty site stretches to the right.

**Prompt:**
```
Three soldiers (UNSC Marines) in olive drab fatigues, grey ballistic vests and open-face helmets walk single file along a ledge on the left third, carrying hand lamps that throw soft warm pools of amber light, small against a vast wall of silver-grey alien architecture (Forerunner architecture) with thin blue light lines. The right two thirds continue as a wide empty site: still stone, a calm pool and drifting mist, with a dim centre band. One pale arc of a broken ring-world (Installation 04, the broken Halo ring) hangs in the ochre sky. Cold slate shadows, a careful counting of what was left. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### END-3 The last name in white (section: WHAT HELD)
- **Shows:** Reef at the board, chalk in her hand, the newest mark white among rows of red.
- **From the text:** "The sergeant chalked the last / name on the board white. Then / she put the chalk in her pocket / and kept it."
- **Pan:** slow zoom in; the board on the right third, Reef in profile on the left.

**Prompt:**
```
A cramped corridor of a grey industrial platform (the Forward Outpost). A battered metal plate on a bulkhead covered in rows of chalk marks, most in red, a few in white, fills the right third, the newest mark bright white. On the left stands a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, blue shoulder band, rifle slung, steady, watchful, seen in profile with her face in shadow, closing her hand over a small piece of chalk and slipping it into her pocket. The centre is plain dark wall. One warm amber lamp, cold slate steel, understated grief, the chalk marks are only marks. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### END-4 Where they were shut down (section: WHAT CHANGED)
- **Shows:** a dormant ring guardian machine resting on a ledge in a quiet site.
- **From the text:** "Some of the ring's / old guards sleep where they / were shut down."
- **Pan:** right to left; two dim drones sit on the left third, the right continues as a quiet cliffside site.

**Prompt:**
```
Two floating silver-grey drone machines (Forerunner Sentinels), each with a single dark blue lens, sit powered down and tilted on a stone ledge against a wall of silver-grey alien architecture (Forerunner architecture) with thin blue light lines, on the left third. Their orange cutting beams are off. The right two thirds continue as a calm cliffside view: still water, soft mist, one empty bridge, a faint arc of a broken ring-world (Installation 04, the broken Halo ring) in the sky, with a dim calm centre. Quiet, not safe, a held breath. Pale blue dawn light, a trace of warm amber on a distant lamp. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### END-5 A war ends in paperwork (section: WHAT CHANGED)
- **Shows:** the sergeant reading a note aloud in the mess to two listeners.
- **From the text:** "The sergeant read it aloud / in the mess. Then she folded / it very small"
- **Pan:** left to right; Reef stands on the left third with the paper, the two listeners sit on the right.

**Prompt:**
```
A mess hall inside a long battered gunmetal-grey warship (a UNSC warship), emergency amber lighting, exposed pipes. On the left third stands a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, blue shoulder band, rifle slung, steady, watchful, holding a single pale sheet of paper in both hands and reading it aloud, her face half in shadow. On the right, two soldiers (UNSC Marines) in olive drab fatigues sit at a bolted table with bowed heads, listening, in dark silhouette. The centre is a dark empty stretch of table. Tired, understated, the quiet of a war ending without cheers. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### END-6 They saluted (section: THE CORE)
- **Shows:** volunteers saluting toward an empty glowing doorway on a simulation range; no figure is shown.
- **From the text:** "Some of you saluted. The / AI wrote that down too, and / did not say what it thought."
- **Pan:** slow zoom in; the doorway of faint hard light on the right third, two volunteers on the left, one saluting.

**Prompt:**
```
A bare indoor training range with plain grey walls. On the right third, an empty tall rectangle of soft pale blue hard light stands like a doorway, with nobody in it, only a shimmer and a faint glow on the floor. On the left, two volunteers in bulky powered combat armour (Spartan MJOLNIR armour) with smooth rounded helmets and mirrored amber visors, matte plates, stand side by side in dark silhouette facing it, one raising a hand in a salute. The centre is dim and still. Reverent, uncertain, understated, cold slate light, a thin warm amber edge on the armour. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### END-7 Held the door (section: THE VOLUNTEERS)
- **Shows:** Kiln, Quill and the player on watch at a door while the bunks sleep behind them.
- **From the text:** "They became the ones who held / the door while the others slept."
- **Pan:** right to left; the three on watch sit on the right third, a dim archway of bunks on the left.

**Prompt:**
```
A dim corridor on a grey industrial platform (the Forward Outpost), a heavy welded door at the right third. Three volunteers stand on watch in front of it in strong silhouette: a broad armoured veteran (Kiln, a Spartan veteran) in his forties, red shoulder band, a small lopsided clay charm hanging from his chest plate; a young armoured scout (Quill, a Spartan scout) in her twenties, white shoulder band, a worn paper logbook in her gloved hand; and a faceless armoured volunteer (the player, a Spartan volunteer), visor down, plain grey-olive plates. On the left, an open archway shows a few bunks in soft dark. The centre is dark. Dutiful, tender, understated, warm amber lamp, cold slate steel. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

### END-8 The next transport (section: THE NEXT DOOR)
- **Shows:** a new transport at the pad, the sergeant waiting at the lock with her measuring look.
- **From the text:** "A new transport is on the / pad. A new volunteer is on it. / The sergeant is already at the / lock with her measuring look."
- **Pan:** slow zoom out; the lock and Reef on the left third, the transport and the broken ring arc on the right.

**Prompt:**
```
The dark end of a derelict refit platform (the Forward Outpost) of grey industrial trusses and hull plates. On the left third, a woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, blue shoulder band, rifle slung, steady, watchful, stands waiting at a lit lock in warm amber light. On the right, a small battered transport ship (a UNSC Pelican dropship) settles onto a landing pad under a vast banded ochre-and-cream gas giant (Threshold) with one drifting arc of a shattered colossal ring-world (Installation 04, the broken Halo ring), its inner face still carrying grassland, water and cloud, now broken into floating fragments. The centre is calm dark space. A new beginning, patient, the long watch, cold slate with a warm amber lock light. painterly science-fiction concept art, matte painting, early-2000s military sci-fi art direction, muted cold palette of gunmetal, slate blue and bone white with warm amber work lights, bold silhouettes, large simple shapes, limited fine detail, cinematic wide shot, calm darker centre, no text, no letters, no logos
```

## Character sheets: main cast

### SHEET REEF
- **Who:** Tamsin Ouko, 34, marine sergeant seconded to the volunteer detachment, former hull rigger; blue shoulder band, rifle slung, a dent in her helmet, steady and watchful. No face described: show helmet and shadowed face. Add face details here if you want them.
- **Appears in:** OPEN-8, END-3, END-5, END-8.

**Prompt:**
```
A woman marine sergeant (Reef, a UNSC Marine sergeant) in her thirties, olive drab fatigues, grey ballistic vest and an open-face helmet with a visible dent, blue shoulder band, rifle slung (a UNSC MA5B assault rifle), worn rigger's work gloves, steady watchful posture, face softly shadowed under the helmet brim. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET KILN
- **Who:** Dov Reznik, 41, veteran gunner and mentor; red shoulder band, a small lopsided clay charm on his chest plate, broad build. No face described: helmet on, visor down. Add face details here if you want them.
- **Appears in:** END-7 (and as one of the armoured volunteers in OPEN-6, END-1, END-6).

**Prompt:**
```
A broad armoured veteran (Kiln, a Spartan veteran) in his forties, bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, red shoulder band, a small lopsided clay charm hanging from his chest plate, heavy squared stance, scuffed but well-kept armour, helmet on. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET QUILL
- **Who:** Sorrel Aldana, 24, young armoured scout and scribe; white shoulder band, a worn paper logbook in her gloved hand. No face described: helmet on, visor down. Add face details here if you want them.
- **Appears in:** END-7.

**Prompt:**
```
A young armoured scout (Quill, a Spartan scout) in her twenties, bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, white shoulder band, a worn paper logbook held in her gloved hand, lighter slimmer build, slightly forward-leaning attentive stance, helmet on. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET PLAYER VOLUNTEER
- **Who:** the faceless player volunteer, an adult in plain starter armour, grey-olive plates, no colour band. No face is ever shown.
- **Appears in:** OPEN-5 (as the unarmoured volunteer), OPEN-8, END-1, END-6, END-7.

**Prompt:**
```
A faceless armoured volunteer (the player, a Spartan volunteer), bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, visor down, plain grey-olive matte plates, no shoulder band, unmarked starter armour (the VOLUNTEER tier, before MARK V), upright patient stance. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET GENERIC MARINE
- **Who:** a generic marine of the detachment in olive drab fatigues, grey ballistic vest and open-face helmet. No face described: turned or shadowed. Add face details here if you want them.
- **Appears in:** OPEN-2, OPEN-5, END-2, END-5.

**Prompt:**
```
A generic marine soldier (a UNSC Marine) in olive drab fatigues, a grey ballistic vest and an open-face helmet, utility belt, gloves, worn boots, rifle slung (a UNSC MA5B assault rifle), relaxed working stance, face softly shadowed under the helmet brim. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

## Character sheets: disc 1 (the alien remnants and recruits)

### SHEET ALIEN SALVAGER (small worker)
- **Who:** The small hunched alien worker with a breathing mask; in the texts it strips galley wire, cuts pod cradles with violet sparks, welds and hauls (the "little ones" and "small ones with the grenades").
- **Appears in:** C01, C02

**Prompt:**
```
A small hunched alien worker (a Covenant Grunt, Unggoy), waist-high to a soldier, a thin stooped body wrapped in a dull violet-grey utility harness, a clear-fronted breathing mask (a Grunt methane mask) over a narrow face, long clawed fingers gripping a glowing violet plasma cutting tool and a coil of salvaged wire, a small pack of scavenged parts on its back. Worn, practical, workmanlike, not menacing. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET ALIEN WARRIOR (tall armoured)
- **Who:** The tall armoured reptilian warrior with split mandibles and glossy purple-blue armour who leads salvage parties and carries glowing violet plasma tools; some wear cloaking that shimmers.
- **Appears in:** C06

**Prompt:**
```
A tall armoured reptilian warrior (a Covenant Elite, Sangheili), over two metres, a long neck and a head with split mandibles, glossy purple-blue plate armour with darker segmented joints, a shoulder guard, a curved violet-glow plasma tool (a Covenant plasma rifle) held low at the side, upright digitigrade stance, proud and disciplined. Armour only a little battered. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET ALIEN HEAVY (towering shield pair)
- **Who:** The towering heavily armoured alien with a huge shield and a glowing arm cannon, seen with the salvage team in the hangar, the override room and the canyon column.
- **Appears in:** none of the simplified scenes (named in the texts of C08, C11, C12); sheet kept for reuse

**Prompt:**
```
A towering heavily armoured alien (a Covenant Hunter, Mgalekgolo), nearly three metres tall, a bulky hunched body in layered dark bronze-grey armour with faint orange glints at the joints, a huge curved shield on one forearm and a thick glowing arm cannon (a Hunter's fuel rod assault cannon) on the other, a small head set low between broad shoulders, slow and immovable stance. Solid, imposing. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET TALLOW
- **Who:** Nessa Ferreira-Boyd, 30, sergeant grade engineer; tool kit, names every tool, talks to machines; "everything has a good reason to break."
- **Appears in:** C03

**Prompt:**
```
A volunteer engineer (Tallow, a Spartan engineer) in her early thirties, bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, a colour-coded shoulder band, a heavy canvas tool roll slung at the hip with worn spanners and a small cable reel, a hand-lamp on the chest plate, smudges of grease on the gauntlets, sturdy practical stance. Face hidden behind the visor (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET MOTHBALL
- **Who:** Aldous Fennimore, 58, gunnery sergeant grade marksman, retired and recalled; folds his clothes, carries a pocket photograph of his late wife, long rifle, slow and careful.
- **Appears in:** C04

**Prompt:**
```
An older marksman (Mothball, a UNSC Marine marksman), a soldier in his late fifties in olive drab fatigues, grey ballistic vest and open-face helmet worn a little back, grey stubble in shadow of the brim, a long rifle (a UNSC SRS99 sniper rifle) held across the chest, a small pale photograph tucked in a vest pocket, neatly folded sleeves, calm, unhurried, patient stance. Face partly shadowed under the helmet (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET SPUD
- **Who:** Wendell Pruitt, 22, private, driver, an orchard farmhand, the youngest on the roster; green, thrilled, writes home on every page; family dog named Crumb.
- **Appears in:** C07

**Prompt:**
```
The youngest volunteer (Spud, a Spartan recruit), a young man in his early twenties, bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, a colour-coded shoulder band, plates a little too clean and new, a folded paper letter tucked into a chest strap, slightly eager, forward-leaning stance. Visor down, face hidden (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET HOLLER
- **Who:** Cass Alderidge, 32, corporal, gunner; a hill-farm Marine and the loudest voice on any gun crew; hoarse by wave six.
- **Appears in:** C08

**Prompt:**
```
A stocky volunteer gunner (Holler, a Spartan gunner) in his early thirties, bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, a colour-coded shoulder band, a coiled throat-mic cable at the collar, a small toy turret charm hung from a chest strap, broad shoulders, planted wide stance with one hand cupped as if calling out. Visor down, face hidden (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET FLINT
- **Who:** Ansel Brandt, 37, staff sergeant grade marksman; fourteen years a designated marksman, held a relay alone for five months; counts breaths, keeps a pebble of salt in his pocket.
- **Appears in:** C09

**Prompt:**
```
A lean volunteer marksman (Flint, a Spartan marksman) in his late thirties, bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, a colour-coded shoulder band, a long precision rifle (a UNSC SRS99 sniper rifle) with a slim scope held low, a small white pebble of salt on a cord at the chest plate, a quiet, still, patient stance. Visor down, face hidden (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET SLOE
- **Who:** Bethan Achterberg, 26, private, runner; flanker, never stands still, knots her bootlaces twice; plays board games as she fights.
- **Appears in:** C10

**Prompt:**
```
A lithe young runner (Sloe, a Spartan runner) in her mid-twenties, light powered combat armour (light Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates trimmed down for speed, a colour-coded shoulder band, bootlaces double-knotted, a short close-combat blade at the hip, springy balanced stance on the balls of her feet. Visor down, face hidden (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET PAPER
- **Who:** Staff sergeant grade medic who writes everything down; three notebooks, labels every wound by number, a clipboard.
- **Appears in:** C11

**Prompt:**
```
A volunteer field medic (Paper, a Spartan medic) in his early forties, bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, a colour-coded shoulder band, a white medical cross panel on the shoulder, a heavy aid satchel at the hip, three small notebooks tucked into a chest strap, a pencil behind the visor rim, steady, patient stance. Visor down, face hidden (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET TORQUE
- **Who:** Calder Voss, 29, corporal, driver; hauler's son, talks to every engine, calls a crash "a bump".
- **Appears in:** C12

**Prompt:**
```
A volunteer driver (Torque, a Spartan driver) in their late twenties, bulky powered combat armour (Spartan MJOLNIR armour) with a smooth rounded helmet and a mirrored amber visor, matte plates, a colour-coded shoulder band, driving gloves with worn knuckles, a short wrench hung at the belt, a small cloth cap folded and tucked into a shoulder strap, relaxed, easy-going stance with weight on one hip. Visor down, face hidden (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET NAILS
- **Who:** Torben Aiello, 35, sergeant grade, drop trooper; eleven years in a drop-and-hit unit, walks straight at the enemy with a shotgun, always has a pocketful of nails.
- **Appears in:** C13

**Prompt:**
```
A hard-set drop trooper (Nails, an ODST veteran) in his mid-thirties, heavy dark powered combat armour with a smooth rounded helmet and a mirrored amber visor, scuffed matte plates, a colour-coded shoulder band, a short pump shotgun (a UNSC M90 shotgun) held low at the hip, a small pouch of iron nails at the belt, dented knee and shoulder plates, wide braced stance, unmoving. Visor down, face hidden (add face details here if you want them). character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

## Character sheets: disc 2 (the infection, the guardian machines and recruits)

### SHEET SPORE-CRAWLER
- **Who:** The small infection form: a tiny bulbous spore-crawler, pale tan, low and fast, from the swamp and tower scenes. Bloodless, shapes only.
- **Appears in:** C15, C16, C17, C19, C20

**Prompt:**
```
A small infection creature (a Flood infection form): a swollen bulbous pale-tan body the size of a dog, soft fleshy skin, a few short thin tendrils for legs, a blunt rounded head without a face, a faint cluster of small growths on its back. Strange and unsettling but clean. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET INFECTED COMBAT FORM
- **Who:** The large infection form, once a salvage crew member: a tall hunched, misshapen humanoid silhouette, pale tan, overgrown with swollen fleshy growths and tendrils. Bloodless, shapes only.
- **Appears in:** C15, C16, C18, C21, C23, C24

**Prompt:**
```
A tall hunched misshapen humanoid silhouette (a Flood combat form), once a person, now overgrown with swollen pale-tan fleshy growths and long tendrils, one arm lengthened into a thick tendril, a lowered head with no face, torn scraps of a purple-blue alien suit (a Covenant Elite's armour) hanging from the shoulders. Grotesque in shape only, smooth clean surfaces. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET GUARDIAN DRONE
- **Who:** The ring's guardian machine: a floating silver-grey drone with a single blue lens that fires a thin orange cutting beam at everyone. Seen in C16, C19 to C22, C25.
- **Appears in:** C16, C20, C21, C22, C25

**Prompt:**
```
A floating silver-grey drone machine (a Forerunner Sentinel): a smooth angular metal body about the size of a small person, two slim angled arm-plates, one large round blue lens at the front, a small orange emitter beneath for a thin cutting beam, faint thin blue light lines along the metal, hovering with no legs. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET BISCUIT
- **Who:** Percy Nakamura-Hale, 28, private first class, marksman and mess cook, from the codex; kit: rifle, a sack of rations, a field stove strapped to his pack. Note: add face details here if you want them.
- **Appears in:** C16

**Prompt:**
```
A young marine (Biscuit, a UNSC Marine) of twenty-eight in olive drab fatigues, a grey ballistic vest and an open-face helmet worn low, a marksman's rifle (a UNSC SRS99 sniper rifle) slung, a sack of rations and a small field stove strapped to his pack, a tin tucked into a vest pocket, friendly and sturdy build, face turned away or in helmet shadow. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET LANTERN
- **Who:** Ilse Marchetti, 27, private, scout, from the codex; kit: hand lamps clipped across her armour, a notebook of stars. Note: add face details here if you want them.
- **Appears in:** C17

**Prompt:**
```
A slight scout (Lantern, a Spartan scout) in bulky powered combat armour (Spartan MJOLNIR armour), a smooth rounded helmet with a mirrored amber visor, matte plates, a shoulder band, small hand lamps clipped to her belt and chest, a small notebook at her hip, a rifle slung. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET SALVE
- **Who:** Marit Okonkwo, 31, sergeant, combat medic, from the codex; kit: medical pack, boiled sweets, heads for the downed first. Note: add face details here if you want them.
- **Appears in:** C18

**Prompt:**
```
A combat medic (Salve, a Spartan medic) in bulky powered combat armour (Spartan MJOLNIR armour), a smooth rounded helmet with a mirrored amber visor, matte plates, a shoulder band, a large medical pack on the back, a satchel at the hip, a rifle slung, a steady and calm stance. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET JUNEBUG
- **Who:** Odalys Quintero-Reid, 24, corporal, runner, from the codex; kit: a flare gun and one lit flare kept in a pocket for luck. Note: add face details here if you want them.
- **Appears in:** C20

**Prompt:**
```
A small, fast young marine (Junebug, a UNSC Marine runner) of twenty-four in olive drab fatigues, a grey ballistic vest and an open-face helmet, a flare pistol at the hip, a bandolier of flares across the chest, one small flare in the breast pocket, light running boots, face turned away or in helmet shadow. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET CINDER
- **Who:** Marisol Tanaka-Wren, 34, sergeant, ODST-type, from the codex; kit: rocket launcher, a pot of coals in her kit. Note: add face details here if you want them.
- **Appears in:** C21

**Prompt:**
```
A sturdy drop-trooper (Cinder, an ODST sergeant) in bulky powered combat armour, a smooth rounded helmet with a mirrored amber visor, matte plates, a shoulder band, a rocket launcher (a UNSC M19 rocket launcher) on the shoulder, rockets on the back, a small metal pot of coals hanging at her belt. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET BRIGAND
- **Who:** Ruben Okafor, 36, sergeant, demolitions, from the codex; kit: grenades, a canvas charge bag, a second charge in a pocket. Note: add face details here if you want them.
- **Appears in:** C22

**Prompt:**
```
A broad demolitions sergeant (Brigand, a Spartan demolitions sergeant) in bulky powered combat armour (Spartan MJOLNIR armour), a smooth rounded helmet with a mirrored amber visor, matte plates, a shoulder band, grenades (UNSC M9 frag grenades) clipped across the chest, a closed canvas charge bag at the hip, a rifle slung. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```

### SHEET GANTRY
- **Who:** Tomasz Idowu, 44, master sergeant, turret man, from the codex; kit: a gunner's harness, gloves, a dog-eared photo of his old gun crew. Note: add face details here if you want them.
- **Appears in:** C23

**Prompt:**
```
A tall, loud, loyal veteran (Gantry, a UNSC Marine gunner) of forty-four in olive drab fatigues, a grey ballistic vest and an open-face helmet, a gunner's harness and heavy gloves, a worn photo tucked in the vest, big steady frame, face turned away or in helmet shadow. character reference sheet, the same character in full-body front, three-quarter, side and back views, neutral standing pose, plain flat light-grey background, even studio lighting, painterly science-fiction concept art, early-2000s military sci-fi art direction, muted palette, no text, no labels, no letters, no logos
```
