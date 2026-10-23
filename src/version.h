/* The build's version (SemVer 2.0 with build metadata). MAJOR.MINOR.PATCH are set by hand here; the build number (git rev-list --count HEAD) and
 * the 7 hex short hash (+ "-dirty" with uncommitted tracked changes) come from the Makefile into src/version.c only (build/version_stamp.h);
 * without git: build 0, hash "nogit". Shown on the title screen and the pause menu (main.c draw_menu). */
#ifndef VERSION_H
#define VERSION_H

#define HALO_VERSION_MAJOR 0
#define HALO_VERSION_MINOR 3
#define HALO_VERSION_PATCH 11

const char *halo_version_string(void);   /* "v0.3.10 build 68 d68b288" */
const char *halo_version_long(void);     /* "Halo: DCE 0.3.10+68.d68b288" */

#endif
