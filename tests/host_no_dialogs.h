/* Host test executables fail on stderr instead of opening Windows dialogs.
 * windows.h is not included: it defines short macros (far, near, IN, OUT, ERROR, min, max, ...) that break test code,
 * so the two kernel32 / CRT calls are declared here with their values. */
#ifdef _WIN32
#include <stdlib.h>
#include <stdio.h>
#define SEM_FAILCRITICALERRORS 0x0001
#define SEM_NOGPFAULTERRORBOX 0x0002
#define SEM_NOOPENFILEERRORBOX 0x8000
__declspec(dllimport) unsigned int __stdcall SetErrorMode(unsigned int mode);
static void __attribute__((constructor)) host_no_dialogs(void) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_error_mode(_OUT_TO_STDERR);
}
#endif
