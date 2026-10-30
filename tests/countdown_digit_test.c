#include <stdio.h>
#include <stdlib.h>
#include "countdown_digit.h"
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(void) {
    const int32_t ms = 1 * 3600000 + 23 * 60000 + 45 * 1000 + 678;   /* 1:23:45.678 */
    CHECK(countdown_digit(ms, 0) == 8);   /* ms % 10 */
    CHECK(countdown_digit(ms, 1) == 7);
    CHECK(countdown_digit(ms, 2) == 6);
    CHECK(countdown_digit(ms, 3) == 5);   /* seconds */
    CHECK(countdown_digit(ms, 4) == 4);   /* tens of seconds */
    CHECK(countdown_digit(ms, 5) == 3);   /* minutes */
    CHECK(countdown_digit(ms, 6) == 2);
    CHECK(countdown_digit(ms, 7) == 1);   /* hours */
    CHECK(countdown_digit(ms, 8) == 0);
    CHECK(countdown_digit(ms, 9) == 0 && countdown_digit(ms, -2) == 0);
    CHECK(countdown_digit(12000000, 4) == 0 && countdown_digit(12000000, 6) == 2 && countdown_digit(12000000, 7) == 3 && countdown_digit(12000000, 8) == 0);   /* the d40 bridge's 3:20:00, tens of minutes 2 */
    for (int32_t t = 0; t < 12000000; t += 997)   /* every digit stays inside its bitmap range 0..9 (tens of seconds / minutes 0..5) */
        for (int i = 0; i <= 8; i++) { int d = countdown_digit(t, i); CHECK(d >= 0 && d <= 9); if (i == 4 || i == 6) CHECK(d <= 5); }
    printf("countdown_digit ok\n");
    return 0;
}
