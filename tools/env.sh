# Sourced by the tools' shell scripts: sets REPO (the repo root) and loads your machine's own
# setup from private/env.sh when it exists (an SDK outside the PATH, library paths, a display).
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ -f "$REPO/private/env.sh" ]; then
    # shellcheck source=/dev/null
    . "$REPO/private/env.sh"
fi
# A build from the checkout bundles everything in src/pkjs/, ignored or not: your calendar token
# and preset belong in private/, where only your own build picks them up.
for f in src/pkjs/config.js src/pkjs/preset.js; do
    if [ -e "$REPO/$f" ]; then
        echo "FAIL $f would go into every build: move it to private/$(basename "$f")" >&2
        exit 1
    fi
done
