/* The loading screen's text lines: squeeze a line to fit the 512 px text sheet with a margin (the menu notes' LIST_KEEP idiom) instead of cutting its left end
 * (her screenshot: "RSION: THE LEVEL STARTS FROM ITS BEGINNING"). Portable, host tested by tests/test_loading_banner.py. */
#ifndef DCE_LOADING_FIT_H
#define DCE_LOADING_FIT_H

#define LOADING_SHEET_W 512
#define LOADING_SAFE_W 480      /* 16 px of margin on each side of the sheet */
#define LOADING_MIN_PCT 60      /* below this the left end is dropped instead (a long file path) */

/* The scale in percent that makes a line of natural width `width` fit LOADING_SAFE_W, 100 when it already does, never below LOADING_MIN_PCT. */
static inline int loading_fit_pct(int width) {
    if (width <= LOADING_SAFE_W) return 100;
    int pct = LOADING_SAFE_W * 100 / width;
    return pct < LOADING_MIN_PCT ? LOADING_MIN_PCT : pct;
}

#endif
