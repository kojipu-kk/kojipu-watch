// Host tests for SDK-free watch code (test/host.test.js compiles and runs each *_test.c with the
// computer's C compiler). A test file lists the watch sources it needs on a line
// "// sources: fit.c text_metrics.c" (paths under src/c), includes this header, and defines tests().
#pragma once
#include <stdio.h>
#include <string.h>

static int check_fails, check_runs;
#define CHECK(cond) do { check_runs++; if (!(cond)) { check_fails++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { long _a = (long)(a), _b = (long)(b); check_runs++; if (_a != _b) { check_fails++; \
    printf("FAIL %s:%d: %s == %s (%ld != %ld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

static void tests(void);
int main(void) {
    tests();
    printf("%s %d checks, %d failed\n", check_fails ? "FAIL" : "OK", check_runs, check_fails);
    return check_fails ? 1 : 0;
}
