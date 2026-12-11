/* The build's version strings (src/version.h). */
#include "version.h"
#include "dce_mem.h"

#ifndef HALO_BUILD_NUMBER
#define HALO_BUILD_NUMBER HALO_BUILD   /* no stamp (a build without the Makefile): the committed number (#411) */
#endif
#ifndef HALO_BUILD_HASH
#define HALO_BUILD_HASH "nogit"
#endif

#define STR_(x) #x
#define STR(x) STR_(x)
#define VERSION_CORE STR(HALO_VERSION_MAJOR) "." STR(HALO_VERSION_MINOR) "." STR(HALO_VERSION_PATCH)

static int version_dev;   /* a dev image (main.c, /cd/devmode.bin 'DEVM'): 'Debug Mode' after the build; also set by the title's unlock code (menu.c) */
void halo_version_set_dev(int dev) { version_dev = dev != 0; }
const char *halo_version_string(void) {
    return version_dev ? "v" VERSION_CORE " Build " STR(HALO_BUILD_NUMBER) " Debug Mode (" HALO_BUILD_HASH ")" : "v" VERSION_CORE " Build " STR(HALO_BUILD_NUMBER) " (" HALO_BUILD_HASH ")";
}

const char *halo_version_long(void) {
    return "Halo: DCE " VERSION_CORE "+" STR(HALO_BUILD_NUMBER) "." HALO_BUILD_HASH;
}
