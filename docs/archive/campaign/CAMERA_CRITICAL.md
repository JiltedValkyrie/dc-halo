# Camera-critical cutscene scenes (Scholar, #319; research, no code)

Written for: Lead and the camera editor (Junior). A camera edit on any row marked CRITICAL waits for Lead. Rule for every row: keep the subject in frame, the eye line and the reveal target on the same screen point, and the cut points and side of the line. Only distance, height and move speed may change.

Scene ids are the header ids in docs/cutscenes/<map>_<scene>.md (`scene <id>`). Where the editor shows a different id, Junior confirms it in the editor before the rule is applied.

## CRITICAL: framing carries the beat

| Scene id | Map | Doc | Reason (the beat that must stay framed) |
|---|---|---|---|
| x10 | a10 | a10_x10.md | Opening reveal: the Autumn drops out of slipspace over Halo, Keyes and Cortana on the bridge. The first look at Halo. |
| x20 | a10 | a10_x20.md | Cortana introduction on the bridge ("They let me pick"). Her face and the line of sight carry the character. |
| x20_handover | a10 | a10_x20_handover.md | Keyes hands the Chief the M6D. First weapon the player holds; the hand and pistol must read. Not skippable. |
| x30 | a10 | a10_x30.md | Lifeboat punches out past the cruiser, atmosphere burn. Set-piece; the lifeboat must stay in shot. |
| rescue | a50 | a50_rescue.md | Keyes in the cell; first Hunter and Elite close-ups. Character introduction of the two enemy types. |
| x50 | c10 | c10_x50.md | Jenkins' helmet cam, Keyes' squad meets the Flood. The first Flood reveal; the Flood must appear in frame. |
| extraction | c10 | c10_extraction.md | "I am the Monitor of Installation 04." Spark's introduction. His face and voice line carry it. |
| insertion | c20 | c20_insertion.md | Spark teleports into the Library. Reveal of the room and of Spark arriving. |
| insertion (x10 per issue #144) | c40 | c40_insertion.md | Cortana's warning and Spark's betrayal; the Chief turns at the end (#144). Chief's face and turn carry the beat. Confirm the id: the doc says "insertion", the issue says "x10". |
| captain (x20 per Lead) | d20 | d20_captain.md | Keyes taken by the Proto-Gravemind: "the chip, Chief". Keyes' face and the reach of the Gravemind are the beat (#147). No `x20` id exists in docs/cutscenes; Junior confirms the editor id. |
| insertion | d20 | d20_insertion.md | Banshee drop onto the T&R hull; the rifle on the ground. First look at the hull and the drop. |
| insertion | d40 | d40_insertion.md | The crashed Autumn seen from the Banshee; Cortana's countdown. Reveal of the crashed ship. |
| bridge (x70_bridge) | d40 | d40_bridge.md | Spark on the bridge, Cortana stalls him; the display shatter is the beat. The shot on the shatter must stay framed. |
| lose | d40 | d40_lose.md | The Autumn blows with the Chief aboard. Loss beat; the blast must stay in shot. |
| x70 finale | d40 | d40_x70.md | Chief in the left seat, "ENGINE TEMP CRITICAL", "Fancy a look?", helmet off, galaxy pan. Last reveal of the game. |
| x70 legendary | d40 | d40_x70_legendary.md | "This is it, baby. Hold me." Johnson and Elite hug; the faces carry it. |

## SAFE to nudge: no face or reveal carries the beat

| Scene id | Map | Doc | Note |
|---|---|---|---|
| a30 bridge | a30 | a30_bridge.md | Energy bridge; panel is its own path (F82). |
| energy_lift | a50 | a50_energy_lift.md | Grav lift up; transit. |
| extraction | a50 | a50_extraction.md | Hangar escape; set-piece, the dropship in shot is enough. |
| ledge | b30 | b30_ledge.md | Marines on the ledge; no story beat. |
| map | b30 | b30_map.md | Cortana in the map room; the ring hologram is the only beat. Moderate. |
| extraction_exit | b30 | b30_extraction_exit.md | Pelican hover, Chief jumps aboard; transit. |
| insertion (b40) | b40 | b40_insertion.md | Drop onto the snow; transit. |
| extraction | b40 | b40_extraction.md | Keyes' plan talk; faces x9 are the beat, so moderate: keep faces framed. |
| extraction | c20 | c20_extraction.md | Index taken; set-piece. |
| extraction | c40 | c40_extraction.md | Spark flees, Cortana says "Keyes"; moderate, keep Cortana framed. |
| lift | d20 | d20_lift.md | Grav lift down; transit. |
| fall | d20 | d20_fall.md | The drop; transit. |
| outro | d20 | d20_outro.md | Chief flies out in a Banshee (#148 / #184). Set-piece; the Banshee must stay in shot. Moderate. |

## Open for Lead

- d20 has no `x20` id in docs/cutscenes. The captain scene is `cutscene_captain`. Confirm the editor id before the rule goes on it.
- c40: the doc says `insertion`, the issue title says `x10`. Confirm.
- d40: the doc names the bridge `x70_bridge`; there is no d40 x30 id. Junior's d40 x30 has no source here.
- c40 x20 beat: none in the docs. Not listed; Lead or Junior must name it before any call.
