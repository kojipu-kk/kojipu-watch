#!/usr/bin/env bash
# Build (tools/build.sh: your own build when private/ exists) and install to the Pebble emulator the SAFE way: reuse a RUNNING emulator
# with a plain `pebble install` (hot-installs in place, NO reboot, doesn't clobber a
# session you're watching). Only boots a fresh emulator if none is running, and only
# reboots if a hot install actually fails (wedged bridge). Never kills a healthy emu.
#
# The pebble tool tracks the live emulator (PID + bridge port) in /tmp/pb-emulator.json;
# `pebble install` reuses it. Source TT_DEV_STATE is reset to 0 after each build, so the
# build artifact carries the dev state while the tree stays clean.
#
#   tools/dev-run.sh [visual|headless] [STATE]   STATE = TT_DEV_STATE (0..6, 9=cycle, 10=long texts; default 0)
#   tools/dev-run.sh shot [name]                 screenshot the running emulator -> temp/
#   tools/dev-run.sh stop                      stop the emulator
#   env PLAT=gabbro tools/dev-run.sh ...       any of these on the round model (default emery)
set -uo pipefail
PLAT="${PLAT:-emery}"   # the model; the round one: env PLAT=gabbro tools/dev-run.sh ...
. "$(dirname "$0")/env.sh"; DEV="$REPO/src/c/dev.h"; TMP="$REPO/temp"
cd "$REPO"; mkdir -p "$TMP"
TS="$(date +%Y%m%d-%H%M%S)"; LOG="$TMP/$TS-run.log"
( ls -1t "$TMP"/*-run.log 2>/dev/null | tail -n +11 | xargs -r rm -f ) || true

running() { pgrep -x qemu-pebble >/dev/null 2>&1 && [ -f /tmp/pb-emulator.json ]; }
emu_pid() { pgrep -x qemu-pebble 2>/dev/null | head -1; }

case "${1:-}" in
  stop) pebble kill >/dev/null 2>&1 || true; pkill -9 -x qemu-pebble 2>/dev/null || true
        rm -f /tmp/pb-emulator.json; echo "emulator stopped"; exit 0 ;;
  shot) OUT="$TMP/$TS-${2:-shot}.png"
        # Straight from the display through the QEMU monitor: pebble screenshot asks the watch, and
        # stops answering after the settings page has saved; the monitor needs nothing from it.
        python3 - "$PLAT" "$OUT" <<'PY' && echo "$OUT" || echo "screenshot failed (is the $PLAT emulator running?)"
import json, os, socket, sys
from PIL import Image
plat, out = sys.argv[1], sys.argv[2]
live = []
for v in json.load(open('/tmp/pb-emulator.json')).get(plat, {}).values():
    try:
        os.kill(v['qemu']['pid'], 0); live.append(v['qemu']['monitor'])
    except (KeyError, OSError):
        pass
if len(live) != 1:
    sys.exit(1)
ppm = out[:-4] + '.ppm'
s = socket.create_connection(('127.0.0.1', live[0]), timeout=10)
def prompt():
    buf = b''
    while not buf.endswith(b'(qemu) '):
        c = s.recv(4096)
        if not c:
            sys.exit(1)
        buf += c
prompt()
s.sendall(('screendump %s\n' % ppm).encode())
prompt()
s.close()
im = Image.open(ppm).convert('RGB')
os.remove(ppm)
# the dump is dimmed (levels 0, 33, 66, 100): back to the watch's own 0, 85, 170, 255
im.point(lambda v: min(3, int(v * 3 / 100.0 + 0.5)) * 85).save(out)
PY
        exit 0 ;;
  recover) # "Waiting for the firmware to boot" hangs = corrupt writable flash (from a
           # kill -9 mid-write). Regenerate it from the pristine .bz2, then cold boot.
        [ -n "${WAYLAND_DISPLAY:-}" ] && export SDL_VIDEODRIVER=wayland
        pebble kill >/dev/null 2>&1 || true; pkill -9 -x qemu-pebble 2>/dev/null || true
        rm -f /tmp/pb-emulator.json
        FLASH=$(echo ~/.local/share/pebble-sdk/*/$PLAT/qemu_spi_flash.bin)
        [ -f "$FLASH" ] && mv "$FLASH" "/tmp/corrupt-spi-$TS.bin" && echo "regenerated flash"
        timeout 75 pebble install --emulator "$PLAT" >"$LOG" 2>&1 && echo "recovered" || echo "still wedged (see $LOG)"
        exit 0 ;;
esac

MODE=visual; case "${1:-}" in visual|headless) MODE="$1"; shift;; esac
STATE="${1:-0}"
if [ "$MODE" = visual ]; then
  # on Wayland, SDL's own pick can be kmsdrm, which fights the compositor and hangs
  [ -n "${WAYLAND_DISPLAY:-}" ] && export SDL_VIDEODRIVER=wayland
else
  export SDL_VIDEODRIVER=offscreen
fi

# Build with the dev state, then immediately reset source to 0 (artifact keeps the state).
sed -i "s/#define TT_DEV_STATE [0-9]*/#define TT_DEV_STATE $STATE/" "$DEV"
echo "> build (TT_DEV_STATE=$STATE, $MODE)…"
ok=1; PBW="$("$REPO/tools/build.sh" 2>>"$LOG" | tail -1)" && [ -f "$PBW" ] || ok=0
sed -i "s/#define TT_DEV_STATE [0-9]*/#define TT_DEV_STATE 0/" "$DEV"
[ "$ok" = 1 ] || { echo "BUILD FAILED:"; grep -aiE 'error:' "$LOG" | tail -6; exit 1; }

if running; then
  echo "> reusing emulator (pid $(emu_pid)) — hot install, no reboot"
  if ! pebble install --emulator "$PLAT" "$PBW" >>"$LOG" 2>&1; then
    echo "  hot install failed — bridge wedged, rebooting once"
    pebble kill >/dev/null 2>&1 || true; pkill -9 -x qemu-pebble 2>/dev/null || true
    rm -f /tmp/pb-emulator.json
    pebble install --emulator "$PLAT" "$PBW" >>"$LOG" 2>&1 || { echo "FAIL install (see $LOG)"; exit 1; }; sleep 12
  fi
else
  echo "> no emulator running — booting one ($MODE)"
  rm -f /tmp/pb-emulator.json   # clear stale state that would make install hang on a dead qemu
  pebble install --emulator "$PLAT" "$PBW" >>"$LOG" 2>&1 || { echo "FAIL install (see $LOG)"; exit 1; }; sleep 14
fi
pebble emu-button click back >/dev/null 2>&1 || true
echo "> done (pid $(emu_pid), log $LOG).  Screenshot: tools/dev-run.sh shot <name>"
