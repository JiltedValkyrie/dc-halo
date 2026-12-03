/* join_reason_native (src/net/join_reasons.h): every refusal code 0..20 and what the JOIN page does with it. Prints "CODE <n> <reason name>". */
#include <stdio.h>
#include "menu.h"
#include "net/join_reasons.h"
static const char *name(unsigned r) {
    switch (r) {
    case MENU_NATIVE_VERSION: return "VERSION";
    case MENU_NATIVE_PASSWORD: return "PASSWORD";
    case MENU_NATIVE_FULL: return "FULL";
    case MENU_NATIVE_NOT_OPEN: return "NOT_OPEN";
    case MENU_NATIVE_NO_VPN: return "NO_VPN";
    case MENU_NATIVE_DISCORD: return "DISCORD";
    case MENU_NATIVE_ADDRESS_FULL: return "ADDRESS_FULL";
    case MENU_NATIVE_REJECTED: return "REJECTED";
    default: return "OTHER";
    }
}
int main(void) {
    for (unsigned c = 0; c <= 20; c++) printf("CODE %u %s\n", c, name(join_reason_native(c)));
    printf("CODE 255 %s\nCODE 65535 %s\n", name(join_reason_native(255)), name(join_reason_native(65535)));
    return 0;
}
