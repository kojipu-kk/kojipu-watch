#!/usr/bin/env bash
# Golden screenshots: tools/golden.py (its header says what each command does). Log: logs/golden.log
#   tools/golden.sh ab                 the working tree against HEAD, both watches
#   tools/golden.sh ab --plat gabbro   one watch
set -uo pipefail
. "$(dirname "$0")/env.sh"; cd "$REPO"
mkdir -p logs; LOG="$REPO/logs/golden.log"
exec > >(tee "$LOG") 2>&1
[ -n "${SDL_VIDEODRIVER:-}" ] || { [ -n "${WAYLAND_DISPLAY:-}" ] && export SDL_VIDEODRIVER=wayland || export SDL_VIDEODRIVER=offscreen; }
echo "> $(date '+%F %T') golden $*, as $(whoami) on $(hostname), $(git log --oneline -1)"
python3 tools/golden.py "$@"
