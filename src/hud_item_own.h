/* #551: the pickup lines of the Halo 2 guns the host maps' item messages (ui\hud\hud_item_messages, 46 strings) do not name. MULTIPLAYER only (hud_game.c).
 * Items string HUD_ITEM_OWN + 2 k is row k's pickup line and + 1 its ammo line, the same pairs as the tag's (level.c shows pickup_message + 1 for ammo); the
 * name is what the swap prompt shows after "Picked up " (a key of the language tables, as the tag's names are). Same wording as the tag's lines.
 * tools/assets/mp_h2_assets.py pickup_messages reads this file: a gun whose line the host's list lacks gets the row here with the same pickup text. */
#ifndef HUD_ITEM_OWN_H
#define HUD_ITEM_OWN_H

#define HUD_ITEM_OWN 0x100   /* past the tag's strings */

static const char *const hud_item_own[][3] = {   /* pickup line, ammo line, name */
    {"Picked up a battle rifle", "Picked up %d rounds for battle rifle", "a battle rifle"},
    {"Picked up a magnum", "Picked up %d rounds for magnum", "a magnum"},
    {"Picked up a submachine gun", "Picked up %d rounds for submachine gun", "a submachine gun"},
    {"Picked up a carbine", "Picked up %d rounds for carbine", "a carbine"},
    {"Picked up a beam rifle", "Picked up %d rounds for beam rifle", "a beam rifle"},
};

#endif
