#!/usr/bin/env bash
# Release the watchface: bump the version, check the fonts, build from scratch, commit the bump.
# The build is tools/build.sh: your own build when private/ exists, else the store app.
# private/release-hook.sh, when present, runs last with the .pbw path and the version
# (for example to copy the .pbw where your phone picks it up).
#
# Every release bumps the version, so the build sitting on the watch is always
# identifiable in the Pebble app:
#   tools/release.sh              patch bump   2.0.0 -> 2.0.1   (default)
#   tools/release.sh minor        minor bump   2.0.1 -> 2.1.0
#   tools/release.sh major        major bump   2.1.0 -> 3.0.0
#   tools/release.sh keep         re-release the current version, no bump
#   tools/release.sh --no-commit  bump + build, but leave the bump in the working tree
#
# The version lives in package.json (authoritative — it is what lands in the .pbw)
# and is mirrored into the main.c header comment. Version numbers only ever go UP:
# a failed build KEEPS the bump, so a number is never reused for different code.
set -euo pipefail
. "$(dirname "$0")/env.sh"
TMP="$REPO/temp"
LOG="$TMP/$(date +%Y%m%d-%H%M%S)-release.log"
cd "$REPO"
mkdir -p "$TMP"
( ls -1t "$TMP"/*-release.log 2>/dev/null | tail -n +11 | xargs -r rm -f ) || true   # keep last 10

BUMP=patch
COMMIT=1
for a in "$@"; do
    case "$a" in
        patch|minor|major|keep) BUMP="$a" ;;
        --no-commit)            COMMIT=0 ;;
        -h|--help)              sed -n '2,17p' "$0"; exit 0 ;;
        *) echo "unknown argument: $a  (patch|minor|major|keep|--no-commit)" >&2; exit 2 ;;
    esac
done

# --- clean tree (before the bump, which itself edits package.json + main.c) ---
if git rev-parse --git-dir >/dev/null 2>&1 && \
   [ -n "$(git status --porcelain)" ]; then
    echo "> uncommitted or staged changes:"
    git status --short
    echo "> commit them first, so the release commit can rebuild exactly what ships"
    echo "  (a failed release left its version bump: commit package.json and src/c/main.c, then run with keep)"; exit 1
fi

# --- test switches off in the commit itself (the release commit must build what ships) ---------
grep -q '^#define TT_FIXTURE 0$' src/c/dev.h && grep -q '^#define TT_DEV_STATE 0$' src/c/dev.h || {
    echo "> src/c/dev.h has a test switch on (TT_FIXTURE or TT_DEV_STATE): set it to 0 and commit first"; exit 1; }

# --- version -----------------------------------------------------------------
set_version() {   # $1 = version string; writes package.json + the main.c header
    python3 - "$1" <<'PY'
import io, re, sys
v = sys.argv[1]
s = io.open('package.json', encoding='utf-8').read()
s = re.sub(r'("version"\s*:\s*")[^"]+(")', lambda m: m.group(1) + v + m.group(2), s, count=1)
io.open('package.json', 'w', encoding='utf-8').write(s)
PY
    sed -i "2s/v[0-9]\+\.[0-9]\+\.[0-9]\+/v$1/" src/c/main.c
}

CUR="$(python3 -c 'import json; print(json.load(open("package.json"))["version"])')"
if [ "$BUMP" = keep ]; then
    NEW="$CUR"
else
    IFS=. read -r MA MI PA <<< "$CUR"
    case "$BUMP" in
        major) MA=$((MA + 1)); MI=0; PA=0 ;;
        minor) MI=$((MI + 1)); PA=0 ;;
        patch) PA=$((PA + 1)) ;;
    esac
    NEW="$MA.$MI.$PA"
    set_version "$NEW"
    echo "> version $CUR -> $NEW ($BUMP)"
fi

# --- build -------------------------------------------------------------------
# never ship the dev injectors (calendar state / forced power zone)
sed -i 's/#define TT_DEV_STATE [0-9]*/#define TT_DEV_STATE 0/' src/c/dev.h
sed -i 's/#define TT_DEV_PZONE [0-9]*/#define TT_DEV_PZONE 0/' src/c/dev.h
sed -i 's/#define TT_DEV_TZ "[^"]*"/#define TT_DEV_TZ ""/' src/c/dev.h
sed -i 's/#define TT_FIXTURE [0-9]*/#define TT_FIXTURE 0/' src/c/dev.h   # the golden screenshots' still clock
# the committed fonts + icons.h must match fonts/*.txt (and survive the SDK packer):
# a release never rebuilds them behind your back, so the release commit always
# contains exactly what ships. Stale -> run tools/fontc.py build, commit, re-release.
echo "> checking fonts…"
if ! uv run --quiet --no-project --python 3.12 --with fonttools --with freetype-py \
        tools/fontc.py check >> "$LOG" 2>&1; then
    echo "FONT CHECK FAILED:"; tail -8 "$LOG"; exit 1
fi
if ! python3 tools/embed-fonts.py --check >> "$LOG" 2>&1; then   # the settings page's preview fonts too
    echo "FONT CHECK FAILED:"; tail -2 "$LOG"; exit 1
fi
# ALWAYS clean first: waf does not track package.json, so an incremental build
# happily reuses a stale appinfo.json and ships the PREVIOUS version number in the
# .pbw — which is exactly the confusion the auto-bump exists to remove.
echo "> building… (log: $LOG)"
if ! PBW="$("$REPO/tools/build.sh" --clean 2>> "$LOG" | tail -1)" || [ ! -f "$PBW" ]; then
    echo "BUILD FAILED:"; grep -aiE 'error|FAIL' "$LOG" | tail -10
    echo "> version stays at $NEW (numbers only go up) — nothing released"
    echo "  fix the build, commit package.json and src/c/main.c, then run again with keep"
    exit 1
fi

# --- commit the bump ---------------------------------------------------------
# Only once the build is known good. main.c joins the commit only when the version
# line is its ONLY change, so an in-progress edit is never swept in behind you.
if [ "$COMMIT" = 1 ] && [ "$NEW" != "$CUR" ] && git rev-parse --git-dir >/dev/null 2>&1; then
    FILES=(package.json)
    CHANGED="$(git diff -U0 -- src/c/main.c | grep -cE '^[+-][^+-]' || true)"
    if [ "${CHANGED:-0}" -le 2 ]; then
        FILES+=(src/c/main.c)
    else
        echo "> main.c has other uncommitted edits — committing package.json only"
    fi
    git add "${FILES[@]}"
    git commit -q -m "release: bump version to $NEW" -- "${FILES[@]}"
    echo "> committed: release: bump version to $NEW  (not pushed — run 'syw' or git push)"
fi

echo "> released v$NEW -> $PBW ($(du -h "$PBW" | cut -f1))"
if [ -f "$REPO/private/release-hook.sh" ]; then
    bash "$REPO/private/release-hook.sh" "$PBW" "$NEW"
fi
