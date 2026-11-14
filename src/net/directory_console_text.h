/* Console setup wording, approved 2026-11-05 (relayed by Lead). Fit on the panel still to be checked. All of it in this one place. */
#ifndef DCE_DIRECTORY_CONSOLE_TEXT_H
#define DCE_DIRECTORY_CONSOLE_TEXT_H
#define DCON_TEXT_BUTTON "SET UP"
#define DCON_TEXT_OFFER "Saves online setup to this VMU. Connects to the internet."
#define DCON_TEXT_CONNECTING "Connecting..."
#define DCON_TEXT_DIALLING "Dialling. About 30 seconds."   /* the modem dials (Gouache 2026-11-10) */
#define DCON_TEXT_SAVING "Saving to VMU. Do not remove it."
#define DCON_TEXT_FAILED "Setup did not finish. Try again."   /* #339 (Gouache 2026-11-14): any other reason */
#define DCON_TEXT_LOST "The connection dropped. Try again."   /* a setup that failed with the link lost (Gouache 2026-11-10; words 2026-11-14) */
/* #339 (Gouache 2026-11-14): a failed setup holds one of these until a button press (directory_setup_view_t.why); the code goes to serial only. */
#define DCON_TEXT_NO_CONFIG "This disc cannot go online. LOCAL (LAN) still works."
#define DCON_TEXT_NO_NETWORK "No network found. Check the cable or modem, then try again."
#define DCON_TEXT_SERVER "The server did not answer. Try again later."
#define DCON_TEXT_VERIFY "The server could not be verified. Try again later."
#define DCON_TEXT_VMU_SAVE "Could not save to the VMU. Reinsert it, then try again."
#define DCON_TEXT_NO_VMU "Insert a VMU to continue."
#define DCON_TEXT_MEMORY "Not enough memory. Return to the title screen, then try again."
#define DCON_TEXT_DAMAGED "The saved setup is damaged. Set it up again."
#define DCON_TEXT_CLOCK "The console clock is not set. Set it, then try again."
#endif
