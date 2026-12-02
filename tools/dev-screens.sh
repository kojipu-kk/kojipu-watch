#!/usr/bin/env bash
# Dev harness: force each calendar-row state via TT_DEV_STATE, build, install to a
# headless emulator, and screenshot. Output -> temp/<ts>-dev-<n>.png (gitignored).
# Restores TT_DEV_STATE=0 at the end so a normal build ships real data.
#
#   1 normal   2 pre(15min)   3 during(red,end-time)   4 during+imminent-next
#   5 tmr(all-day)            6 long title (tap-scroll truncation)
set -uo pipefail
. "$(dirname "$0")/env.sh"
MAIN="$REPO/src/c/main.c"
TS="$(date +%Y%m%d-%H%M%S)"
TMP="$REPO/temp"
LOG="$TMP/$TS-dev.log"
cd "$REPO"
mkdir -p "$TMP"

# Display mode: first arg `visual` (a window) or `headless` (offscreen — use on a remote
# console with no display). Default: visual when a display is set, else headless.
# Remaining args are state numbers.
MODE=""
case "${1:-}" in visual|headless) MODE="$1"; shift;; esac
if [ -z "$MODE" ]; then
    [ -n "${WAYLAND_DISPLAY:-}${DISPLAY:-}" ] && MODE=visual || MODE=headless
fi
if [ "$MODE" = "visual" ]; then
    # On Wayland, force SDL's wayland driver. Auto-detect can pick kmsdrm, which fights
    # the compositor for DRM master and hangs on loading.
    [ -n "${WAYLAND_DISPLAY:-}" ] && export SDL_VIDEODRIVER=wayland
else
    export SDL_VIDEODRIVER=offscreen   # headless: remote console / no display
fi
echo "> display mode: $MODE"

# keep only the 10 most recent dev run logs
ls -1t "$TMP"/*-dev.log 2>/dev/null | tail -n +11 | xargs -r rm -f

set_state() { sed -i "s/#define TT_DEV_STATE [0-9]*/#define TT_DEV_STATE $1/" "$MAIN"; }
trap 'set_state 0' EXIT

boot() {
    pebble kill >/dev/null 2>&1 || true
    pkill -9 -x qemu-pebble >/dev/null 2>&1 || true
    rm -f /tmp/pb-emulator.json
    pebble install --emulator emery >>"$LOG" 2>&1 || true
    sleep 10
}

install_app() {   # $1 = the .pbw; retry; restart the emulator if it wedges
    for try in 1 2 3; do
        pebble install --emulator emery "$1" >>"$LOG" 2>&1 && return 0
        echo "  install retry $try" | tee -a "$LOG"; sleep 5
    done
    echo "  emulator wedged — rebooting" | tee -a "$LOG"; boot
    pebble install --emulator emery "$1" >>"$LOG" 2>&1
}

boot
STATES="${*:-1 2 3 4 5 6}"
for st in $STATES; do
    echo "> state $st" | tee -a "$LOG"
    set_state "$st"
    if ! PBW="$("$REPO/tools/build.sh" 2>>"$LOG" | tail -1)" || [ ! -f "$PBW" ]; then
        echo "  BUILD FAILED (see $LOG)"; grep -aiE 'error:|FAIL' "$LOG" | tail -5; continue
    fi
    install_app "$PBW" || { echo "  INSTALL FAILED (see $LOG): no screenshot for state $st"; continue; }
    sleep 3
    pebble emu-button click back >/dev/null 2>&1 || true; sleep 1
    SHOT="$TMP/$TS-dev-$st.png"
    if pebble screenshot --emulator emery "$SHOT" >>"$LOG" 2>&1; then
        echo "  -> $SHOT"
    else
        sleep 4
        pebble screenshot --emulator emery "$SHOT" >>"$LOG" 2>&1 \
            && echo "  -> $SHOT (retry)" || echo "  screenshot failed (see $LOG)"
    fi
done
echo "> done — log: $LOG  (TT_DEV_STATE restored to 0)"
