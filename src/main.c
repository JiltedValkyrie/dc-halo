/* Halo: DCE phase 1: hello world. Prove toolchain + emulator boot. */
#include <kos.h>

KOS_INIT_FLAGS(INIT_DEFAULT);

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    pvr_init_defaults();
    for (int i = 0; i < 300; i++) {
        maple_device_t *c = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *s = c ? (cont_state_t *)maple_dev_status(c) : NULL;
        if (s && (s->buttons & CONT_START)) break;
        pvr_wait_ready();
        pvr_scene_begin();
        pvr_scene_finish();
    }
    return 0;
}
