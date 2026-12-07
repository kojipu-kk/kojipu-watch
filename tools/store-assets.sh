#!/usr/bin/env bash
# Store assets (screenshots, the themes GIF, the banner) from the emery emulator (env PLAT=gabbro: the round one).
#   tools/store-assets.sh                     banner says "Kojipu Watch"
#   tools/store-assets.sh --name "Kojipu Watch"
#   tools/store-assets.sh --glance            only store/emery-glance.gif: a wrist shake on the Everyday face
# Builds and installs the current tree as the store app (never your own build from private/) (TT_DEV_STATE 7 while it builds: run no other build meanwhile), then tools/store-assets.py drives the settings page.
# Output: store/ (committed). Log: logs/store-assets.log
set -uo pipefail
. "$(dirname "$0")/env.sh"; cd "$REPO"
mkdir -p logs; LOG="$REPO/logs/store-assets.log"
exec > >(tee "$LOG") 2>&1
[ -n "${SDL_VIDEODRIVER:-}" ] || { [ -n "${WAYLAND_DISPLAY:-}" ] && export SDL_VIDEODRIVER=wayland || export SDL_VIDEODRIVER=offscreen; }
echo "> $(date '+%F %T') store assets, as $(whoami) on $(hostname), $(git log --oneline -1)"
# a made-up meeting for the screenshots (TT_DEV_STATE 7); the source goes back to 0 whatever happens
DEV="$REPO/src/c/dev.h"
WAS="$(sed -n 's/^#define TT_DEV_STATE \([0-9]*\).*/\1/p' "$DEV")"   # put back as it was
# and the .pbw with the made-up data is deleted, so it can never be uploaded by mistake
trap 'sed -i "s/#define TT_DEV_STATE [0-9]*/#define TT_DEV_STATE $WAS/" "$DEV"; rm -f "$REPO"/build/*.pbw' EXIT
STATE=7; for a in "$@"; do [ "$a" = --glance ] && STATE=8; done   # 8: the Glance GIF (a long meeting at 23:00)
sed -i "s/#define TT_DEV_STATE [0-9]*/#define TT_DEV_STATE $STATE/" "$DEV"
pebble build >/dev/null 2>&1 || { echo "FAIL build"; exit 1; }
sed -i "s/#define TT_DEV_STATE [0-9]*/#define TT_DEV_STATE $WAS/" "$DEV"
timeout 180 pebble install --emulator "${PLAT:-emery}" || { echo "FAIL install (try tools/dev-run.sh stop, then again)"; exit 1; }
TT_STORE_BUILD=$STATE python3 tools/store-assets.py "$@"
ST=$?
echo "> the emulator now runs the store build: tools/dev-run.sh reinstalls a normal one"
exit $ST
