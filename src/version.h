/* The build's version. v0.M.P is the campaign progress in percent (the user, 2026-10-26): v0.3.8 = 38 % of the way to a finished campaign, MINOR the tens, PATCH the ones, so
 * v1.0.0 is the whole campaign. They are set by hand here, by dc-halo-lead (the user's ruling 2026-10-28), from the progress of the ported OpenCE campaign only (deviations do not count), as assessed (docs/VERSIONING.md). The build number
 * (HALO_BUILD below, #411) is committed here too, so any clone of this code shows the same build; the 7 hex short hash (+ "-dirty" with uncommitted tracked changes) comes from git;
 * both go from the Makefile into src/version.c only (build/version_stamp.h). Without git: hash "nogit". Shown on the title screen and the pause menu (main.c draw_menu). */
#ifndef VERSION_H
#define VERSION_H

#define HALO_VERSION_MAJOR 1
#define HALO_VERSION_MINOR 0
#define HALO_VERSION_PATCH 0
/* #411 (her 2026-11-15: a clone built elsewhere showed "b0"): the build number the next numbered image of this code carries, committed. dc-halo-lead sets it before
 * each image (the next number after docs/BUILDS.md's highest row for this version; 1 after a version change) and commits it with the code; a local image never moves it
 * (tools/build_number.py next / name read it, record only adds the row). The Makefile reads it with sed, no Python. */
#define HALO_BUILD 21
/* F-MP-VERSION (her 2026-11-03): the MULTIPLAYER half's own version, the same rule, set by hand by dc-halo-lead like the campaign's (never lowered). A label only: one
 * build counter for every image (docs/BUILDS.md). halo_version_string / halo_version_long do not carry it. */
#define HALO_MP_VERSION_MAJOR 0
#define HALO_MP_VERSION_MINOR 7
#define HALO_MP_VERSION_PATCH 6
/* The screens' and image names' spelling (her 2026-11-03): the percent is the number, two digits: 0,5,5 -> "0.55" (10*5+5), MP 0,1,5 -> "0.15", 1,0,0 -> "1.00". MINOR
 * and PATCH are one digit each, so the two digits are MINOR then PATCH: a literal, built at compile time (menu_draw.c version_text; image names spell it the same way, tools/build_number.py).
 * The two strings below keep "0.5.5" (menu_net.c hash, launcher log tag). */
#define HALO_VERSION_STR_(x) #x
#define HALO_VERSION_STR(x) HALO_VERSION_STR_(x)
#define HALO_VERSION_SHOWN(major, minor, patch) HALO_VERSION_STR(major) "." HALO_VERSION_STR(minor) HALO_VERSION_STR(patch)

void halo_version_set_dev(int dev);   /* a dev image: halo_version_string says "Debug Mode" after the build number */
const char *halo_version_string(void);   /* "v0.3.8 Build 12 (d68b288)" */
const char *halo_version_long(void);     /* "Halo: DCE 0.3.8+12.d68b288" */

#endif
