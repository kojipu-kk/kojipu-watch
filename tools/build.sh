#!/usr/bin/env bash
# Build the .pbw and print its path as the last line (the build's own output goes to stderr).
#
#   tools/build.sh           build (incremental)
#   tools/build.sh --clean   build from scratch (a release does: waf does not track package.json)
#
# Without a private/ folder this is a plain `pebble build` of the checkout: the store app.
# With private/app.json it is your own build: a copy of the checkout in temp/private-build/
# gets your app ID and hosts (private/app.json) and your private/config.js and
# private/preset.js, then builds there. The checkout's tracked files are never changed, and a
# build without private/ never contains your token. See README, "Your own build".
set -euo pipefail
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
CLEAN=0
for a in "$@"; do
    case "$a" in
        --clean) CLEAN=1 ;;
        *) echo "unknown argument: $a  (--clean)" >&2; exit 2 ;;
    esac
done

if [ ! -f "$REPO/private/app.json" ]; then
    cd "$REPO"
    [ "$CLEAN" = 1 ] && { pebble clean >&2 || true; }
    pebble build >&2
    echo "$REPO/build/$(basename "$(pwd -P)").pbw"   # waf names the .pbw after the folder
    exit 0
fi

# Your own build. The copy keeps its build/ between runs, so a dev build stays incremental.
STAGE="$REPO/temp/private-build/kojipu-watch"
[ "$CLEAN" = 1 ] && rm -rf "$STAGE"
mkdir -p "$STAGE"
find "$STAGE" -mindepth 1 -maxdepth 1 ! -name build -exec rm -rf {} +
# what a fresh clone would have, as it is on disk now (uncommitted edits and dev states included);
# ignored files such as src/pkjs/config.js never come along
git -C "$REPO" ls-files -z --cached --others --exclude-standard \
    | rsync -a --from0 --files-from=- "$REPO/" "$STAGE/"
python3 "$REPO/tools/private-build.py" "$REPO/private" "$STAGE" >&2
cd "$STAGE"
pebble build >&2
echo "$STAGE/build/kojipu-watch.pbw"
