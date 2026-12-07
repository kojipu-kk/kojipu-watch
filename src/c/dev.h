// Dev switches: the tools (dev-run, dev-screens, store-assets, release) set these.
#pragma once

// Dev screenshot harness: 0 = real data. tools/dev-screens.sh seds this 1..6 to force
// each calendar state, builds, and screenshots. tools/release.sh forces it back to 0.
#define TT_DEV_STATE 0
// 7 and 8: the store builds (tools/store-assets.sh), made-up data that the phone does not overwrite
#define TT_STORE (TT_DEV_STATE == 7 || TT_DEV_STATE == 8)
// Golden screenshots (tools/golden.py): a still clock and made-up readings (fixture.c). Never 1 in a release.
#define TT_FIXTURE 0
#define TT_DEV_PZONE 0
// Dev: the watch's time zone name for the swap ("" = the real one). The emulator reports
// "UTC+9" where a phone sets "Asia/Tokyo". tools/release.sh forces it back to "".
#define TT_DEV_TZ ""
