// Kojipu Watch: fitting a slot row (fit.h). Plain C: no Pebble SDK, the same rules as src/pkjs/fit.js.

#include "fit.h"

int fit_width(const FitItem it[3], const uint8_t form[3], int gap) {
    int w = 0, n = 0;
    for (int j = 0; j < 3; j++) {
        if (!it[j].n || form[j] == FIT_DROP) continue;
        w += it[j].w[form[j] < it[j].n ? form[j] : it[j].n - 1];
        n++;
    }
    return n ? w + gap * (n - 1) : 0;
}

void fit_row(const FitItem it[3], int room, int gap, uint8_t form[3]) {
    static const int ORDER[3] = { 1, 2, 0 };   // ties and leaving out: the middle, the right, the left
    for (int j = 0; j < 3; j++) form[j] = it[j].n ? 0 : FIT_DROP;
    while (fit_width(it, form, gap) > room) {
        int pick = -1, widest = -1;
        for (int k = 0; k < 3; k++) {
            int j = ORDER[k];
            if (form[j] == FIT_DROP || form[j] + 1 >= it[j].n) continue;   // empty, left out, or at its narrowest
            if (it[j].w[form[j]] > widest) { widest = it[j].w[form[j]]; pick = j; }
        }
        if (pick >= 0) { form[pick]++; continue; }
        // All at their narrowest. As the row always did: the right goes when it does not fit beside
        // the left (the middle may fit then), else the middle.
        uint8_t lr[3] = { form[0], FIT_DROP, form[2] };
        if (form[2] != FIT_DROP && form[0] != FIT_DROP && fit_width(it, lr, gap) > room) form[2] = FIT_DROP;
        else if (form[1] != FIT_DROP) form[1] = FIT_DROP;
        else break;   // a lone left or right item stays, too wide or not (as it always did)
        // the ones that stay start again from their longest forms: shortened only for what is left
        for (int j = 0; j < 3; j++) if (form[j] != FIT_DROP) form[j] = 0;
    }
}
