/* F-THEME-DOSSIER: the menu pages' colours read the theme table. Included after the other headers by menu_widgets.c and menu_draw.c only;
 * the HUD, the FIREFIGHT overlays and the static tables elsewhere keep the constants of menu_widgets.h (FEET FIRST). */
#undef MW_HEAD
#undef MW_BODY
#undef MW_ITEM
#undef MW_MUTE
#undef MW_FAINT
#undef MW_VALUE
#define MW_HEAD (mw_theme->head)
#define MW_BODY (mw_theme->body)
#define MW_ITEM (mw_theme->item)
#define MW_MUTE (mw_theme->mute)
#define MW_FAINT (mw_theme->faint)
#define MW_VALUE (mw_theme->value)
/* DOSSIER v2: the accent and the warning read the theme too (FEET FIRST: the same constants) */
#undef MW_ACCENT
#undef MW_ACCENT_RGB
#undef MW_WARN
#define MW_ACCENT (mw_theme->accent)
#define MW_ACCENT_RGB (mw_theme->accent & 0x00ffffffu)
#define MW_WARN (mw_theme->warn)
