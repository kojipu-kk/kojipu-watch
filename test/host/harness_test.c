// The harness itself: a passing check counts, and the compile flags hold (C99, warnings as errors).
// sources:
#include "check.h"

static void tests(void) {
    CHECK(1 + 1 == 2);
    CHECK_EQ(sizeof(int) >= 4, 1);
}
