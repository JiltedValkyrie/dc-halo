# Button label audit (2026-10-24)

The user's request: every place the game names a button must follow the player's controller / keyboard + mouse preference and their own bindings (REMAP CONTROLS), and
the BUTTON GUIDE page must match what they put. This is the audit, what was changed and what is left for a decision.

## What names a button, and what it reads

| Where | Text | Reads | State |
| --- | --- | --- | --- |
| HUD prompts in a level (swap weapon, action / use, vehicle, device control) | `hud_game.c` binding text | the live map (`controls_effective_map`) | already followed the bindings |
| BUTTON GUIDE page (`menu_draw.c page_guide`) | every action and its binding | the scheme's live map in `menu.controls` | already live; **now** reads (TAP) / (HOLD) on the crouch and swap weapon pair that share a button |
| REMAP page card and capture line | "PRESS THE NEW BUTTON, KEY OR MOUSE ...  START / ESC: CLEAR" | fixed: the capture accepts every device | correct as written |
| DREAMCAST MAGIC HELP page (`level.c gallery_help_draw`) | orbit, pivot, zoom, focus, HUD toggle | the viewer's map (`controls_binding_text`) | already followed the bindings |
| DREAMCAST MAGIC VMU 1 hint "PUSH Y TO TOGGLE HUD" (`vmu_bio.h`, `level.c level_gallery`) | the HUD toggle | **was fixed text Y**; the real binding is SWITCH WEAPON on the viewer's map: Y on DUAL STICK only, HOLD D-PAD UP on CLASSIC and FACE MOVE (the viewer's single stick layout), the wheel on KEYBOARD + MOUSE | **fixed**: `controls_hint_text` builds the hint ("HOLD D-PAD UP TO TOGGLE HUD", "PUSH Y TO TOGGLE HUD", "PUSH WHEEL TO TOGGLE HUD"), a remap is followed |
| Menu footers (A SELECT, B BACK, L / R TAB, LEFT / RIGHT) and "PRESS START", "press LEFT then A" | the menu's own buttons | fixed: the menus are driven by the pad's A / B / START and D-pad, a keyboard's Enter / Esc / arrows / Q / E, never by the rebindable map | correct for a pad, **not for a keyboard + mouse player** (see decision 1) |
| DREAMCAST MAGIC panel hints ("A / B: CLOSE", "UP / DOWN   A: PLAY   B: CLOSE", "D-PAD: TURN MODEL", "TRIGGERS: ZOOM", "START: THE HUD MENU") | the viewer's physical inputs (D-pad turn, triggers, START and the panel's A / B) | fixed physical inputs of the pad | correct for a pad; same keyboard question as the menus |
| Docs (`CONTROLS.md`, README) | tables by scheme | the default maps | `CONTROLS.md` HUD toggle line was stale (said D-pad up on CLASSIC and FACE MOVE and Y on DUAL STICK without the viewer layout, the wheel or the hint): rewritten |

## Decisions for the user (nothing below is built)

1. **Keyboard + mouse menus.** With CONTROL SCHEME = KEYBOARD + MOUSE, the menu footers still draw the pad's A / B / L / R chips and the title says PRESS START.
   Proposal: when that scheme is chosen, draw the chips as key plates (ENTER, ESC, Q, E, UP/DN, LR) and say PRESS ENTER; one flag set from `menu_t.controls.scheme`.
   The gallery panel hints would follow with a small helper. Not done: it changes every page's footer, so it wants her yes.
2. **DUAL STICK on a pad without a second stick.** The BUTTON GUIDE and REMAP keep showing the DUAL STICK map (documented, `CONTROLS.md`), while play uses CLASSIC.
   Proposal: a one line note on the guide ("no 2nd stick: playing as CLASSIC") instead of a second table. Not done.
3. **Keyboard beside a pad.** A plugged keyboard and mouse work beside every pad scheme with OpenCE's defaults; the guide lists the pad map only. Proposal: a short
   KEYBOARD + MOUSE column on the guide. Not done.

OpenCE has no menu or guide text to cite; this is a Dreamcast presentation matter.
