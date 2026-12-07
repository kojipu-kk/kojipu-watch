// Reads rows from stdin (room, then 3 items: n w0..w3) and prints fit_row's forms: test/fit.test.js.
#include <stdio.h>
#include "fit.h"
int main(void) {
    int room;
    while (scanf("%d", &room) == 1) {
        FitItem it[3];
        for (int j = 0; j < 3; j++) {
            int n; if (scanf("%d", &n) != 1) return 1;
            it[j].n = (uint8_t)n;
            for (int f = 0; f < FIT_FORMS; f++) { int w; if (scanf("%d", &w) != 1) return 1; it[j].w[f] = (int16_t)w; }
        }
        uint8_t form[3];
        fit_row(it, room, 4, form);
        printf("%d %d %d\n", form[0] == FIT_DROP ? -1 : form[0], form[1] == FIT_DROP ? -1 : form[1], form[2] == FIT_DROP ? -1 : form[2]);
    }
    return 0;
}
