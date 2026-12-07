// Kojipu Watch: fitting a slot row (docs/fitting.md). No Pebble SDK here, so the host tests
// (test/host/fit_test.c) run it on the computer, and src/pkjs/fit.js does the same on the phone.
#pragma once
#include <stdint.h>

#define FIT_FORMS 4     // the most forms an item has, widest first
#define FIT_DROP 255    // the item is left out: it does not fit even at its narrowest

// One position of a slot row: its forms' widths at their widest content, widest first. n == 0:
// the position is empty.
typedef struct { uint8_t n; int16_t w[FIT_FORMS]; } FitItem;

// The forms for a row's left, middle and right items so they fit `room` px with `gap` px between
// neighbours. All start at their widest; while the row is too wide, the widest item that still has
// a narrower form takes it (a tie: the middle first, then the right, then the left). When every
// item is at its narrowest and the row is still too wide, items are left out as the row always
// did it: the right when it does not fit beside the left, else the middle. A lone left or right
// item stays, even when it alone is too wide.
void fit_row(const FitItem it[3], int room, int gap, uint8_t form[3]);

// The width the chosen forms take, gaps included (0 for an empty row).
int fit_width(const FitItem it[3], const uint8_t form[3], int gap);
