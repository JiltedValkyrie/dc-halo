/* The scenario help screen's text: hud_help.h. */
#include "hud_help.h"

#include <stdio.h>
#include <string.h>
#include "hud_layout.h"
#include "lang.h"
#include "dce_mem.h"

/* OpenCE's names (icon_names[], ui_widget.c:1569-1614) the baked help strings use. device: the word for the device the action sits on (controls_device_text), else its
 * binding ("R", "L + B"). move / left-stick are the left thumbstick on the Xbox, look / right-stick the right one, primary-trigger the right trigger, throw-grenade the left. */
static const struct { const char *name; uint8_t action, device; } tokens[] = {
    { "action", ACT_RELOAD, 0 }, { "rotate-weapons", ACT_SWITCH_WEAPON, 0 }, { "use-equipment", ACT_MELEE, 0 }, { "crouch", ACT_ZOOM, 0 },
    { "jump", ACT_JUMP, 0 }, { "fire", ACT_FIRE, 0 }, { "grenade", ACT_GRENADE, 0 }, { "integrated-light", ACT_FLASHLIGHT, 0 },
    { "primary-trigger", ACT_FIRE, 0 }, { "throw-grenade", ACT_GRENADE, 0 },
    { "move", ACT_FORWARD, 1 }, { "left-stick", ACT_FORWARD, 1 }, { "look", ACT_LOOK_LEFT, 1 }, { "right-stick", ACT_LOOK_LEFT, 1 }
};

int hud_help_token(const char *name, const controls_map_t *map, char *label, size_t size) {
    for (unsigned j = 0; j < sizeof(tokens) / sizeof(tokens[0]); j++) {
        if (strcmp(name, tokens[j].name) || !map) continue;
        if (tokens[j].device) controls_device_text(map, tokens[j].action, label, size);
        else controls_binding_text(map, tokens[j].action, label, size);
        return 1;
    }
    snprintf(label, size, "?");
    return 0;
}

int hud_help_template(const uint16_t *text, int length, char *out, int cap) {
    int k = 0;
    for (int i = 0; i < length && k < cap - 1; i++) {
        const unsigned c = text[i];
        if (c == '\r') continue;
        char a[3];
        const int n = c == '\n' ? (a[0] = '\n', 1) : hud_ascii_unit(c, a);
        for (int j = 0; j < n && k < cap - 1; j++) out[k++] = a[j];
    }
    out[k] = 0;
    /* b40 / c40 Banshee: the Xbox profile's ADVANCED SETUP is this port's CONTROLS page (menu_draw.c INVERT LOOK Y); always the string's last line */
    char *x = strstr(out, "To fly the Banshee like a plane:");
    if (x && strstr(x, "INVERT FLIGHT CONTROL")) k = (int)(x - out) + snprintf(x, (size_t)(cap - (x - out)), "Push the look control up to climb. SETTINGS > CONTROLS > INVERT LOOK Y swaps it.");
    return k < cap ? k : cap - 1;
}

int hud_help_expand_text(const char *text, const controls_map_t *map, char *out, int cap) {
    int k = 0;
    out[0] = 0;
    for (int i = 0; text[i] && k < cap - 1; i++) {
        if (text[i] != '%') { out[k++] = text[i]; continue; }
        char name[24], label[48];   /* PT "as teclas CIMA ESQUERDA BAIXO DIREITA no teclado" is 48 with its 0 */
        int n = 0;
        while (n < 23 && ((text[i + 1] >= 'a' && text[i + 1] <= 'z') || text[i + 1] == '-')) name[n++] = text[++i];
        name[n] = 0;
        hud_help_token(name, map, label, sizeof(label));
        const char *p = LA(label);   /* D2 T: the control's words in the player's language */
        if (!strncmp(p, "the ", 4) && k >= 4 && (!strncmp(out + k - 4, "the ", 4) || !strncmp(out + k - 4, "The ", 4))) p += 4;   /* "Use the %move" */
        k += snprintf(out + k, (size_t)(cap - k), "%s", p);
        if (k > cap - 1) k = cap - 1;
    }
    out[k] = 0;
    return k;
}

int hud_help_expand(const uint16_t *text, int length, const controls_map_t *map, char *out, int cap) {
    char t[HUD_HELP_TEMPLATE];   /* D2 T: the English template is the T table's key (tools/lang_tags.py help_template) */
    hud_help_template(text, length, t, sizeof(t));
    return hud_help_expand_text(LH(t), map, out, cap);
}
