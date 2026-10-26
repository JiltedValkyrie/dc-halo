/* The build's version strings (src/version.h). */
#include "version.h"

#ifndef HALO_BUILD_NUMBER
#define HALO_BUILD_NUMBER 0
#endif
#ifndef HALO_BUILD_HASH
#define HALO_BUILD_HASH "nogit"
#endif

#define STR_(x) #x
#define STR(x) STR_(x)
#define VERSION_CORE STR(HALO_VERSION_MAJOR) "." STR(HALO_VERSION_MINOR) "." STR(HALO_VERSION_PATCH)

const char *halo_version_string(void) {
    return "v" VERSION_CORE " Build " STR(HALO_BUILD_NUMBER) " (" HALO_BUILD_HASH ")";
}

const char *halo_version_long(void) {
    return "Halo: DCE " VERSION_CORE "+" STR(HALO_BUILD_NUMBER) "." HALO_BUILD_HASH;
}
