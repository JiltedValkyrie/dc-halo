/* The build's version. v0.M.P is the campaign progress in percent (the user, 2026-10-26): v0.3.8 = 38 % of the way to a finished campaign, MINOR the tens, PATCH the ones, so
 * v1.0.0 is the whole campaign. They are set by hand here, by dc-halo-lead (the user's ruling 2026-10-28), from the progress of the ported OpenCE campaign only (deviations do not count), as assessed (docs/VERSIONING.md). The build number is the count of IMAGES
 * made at this exact version (docs/BUILDS.md via tools/build_number.py, restarts at 1 when the version changes), and the 7 hex short hash (+ "-dirty" with uncommitted tracked
 * changes) comes from git; both go from the Makefile into src/version.c only (build/version_stamp.h). Without git: hash "nogit". Shown on the title screen and the pause menu (main.c draw_menu). */
#ifndef VERSION_H
#define VERSION_H

#define HALO_VERSION_MAJOR 0
#define HALO_VERSION_MINOR 5
#define HALO_VERSION_PATCH 0

void halo_version_set_dev(int dev);   /* a dev image: halo_version_string says "Debug Mode" after the build number */
const char *halo_version_string(void);   /* "v0.3.8 Build 12 (d68b288)" */
const char *halo_version_long(void);     /* "Halo: DCE 0.3.8+12.d68b288" */

#endif
