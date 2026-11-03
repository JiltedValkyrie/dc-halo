/* The scenario help screen's text (player_help_text_<map>, display_scenario_help): the tag's UTF-16 string with its %name control tokens resolved to this port's
 * controls. Portable (no KOS), host tested by tests/hud_help_test.c. OpenCE interface/ui_widget.c draw_string_and_hack_in_icons :4089-4210 swaps each %name for the
 * button icon of get_icon_type :4799 (icon_names[] :1565-1610); the sticks and triggers (icons 6 / 7) through preferences.game_control_to_xbox_buttons :4155-4160 and
 * remap_sticks_for_local_player :4836-4866. Halo: DCE ADAPT: the Dreamcast pad has other buttons and one stick, so a token becomes words (controls.h). */
#ifndef DCE_HUD_HELP_H
#define DCE_HUD_HELP_H

#include <stddef.h>
#include <stdint.h>
#include "controls.h"

/* The label of token `name` (no '%') in this map: 1 when the token is known, else 0 and label "?". */
int hud_help_token(const char *name, const controls_map_t *map, char *label, size_t size);
/* text[0..length) as the help screen's ASCII into out (cap bytes, always terminated): \r dropped, characters through hud_ascii_unit, tokens through hud_help_token
 * ("Use the %move" does not say "the the"), and the Banshee's Xbox SETTINGS sentence as this port's menu. Returns the chars written. */
int hud_help_expand(const uint16_t *text, int length, const controls_map_t *map, char *out, int cap);

#endif
