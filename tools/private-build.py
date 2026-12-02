#!/usr/bin/env python3
"""Apply private/ to the staged copy that tools/build.sh builds (your own build).

    python3 tools/private-build.py <private dir> <staged copy>

private/app.json:
    uuid            your build's app ID (required; `uuidgen` makes one). A different ID from the
                    store app's, so both can be on one watch and keep their own settings.
    name            optional: the name on the watch, for example "Kojipu Watch (mine)"
    domains         optional: hosts to add to the Internet permission (your calendar server)
    internetReason  optional: the Internet permission's reason, naming those hosts

private/config.js and private/preset.js, when present, go to src/pkjs/ in the copy.
Nothing is printed from config.js: it holds your token.
"""
import json
import os
import re
import shutil
import sys
from typing import NoReturn

UUID = re.compile(r"[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}")


def fail(msg) -> NoReturn:
    sys.exit("FAIL private/app.json: " + msg)


def main():
    priv, stage = sys.argv[1], sys.argv[2]
    try:
        app = json.load(open(os.path.join(priv, "app.json"), encoding="utf-8"))
    except ValueError as e:
        fail("not valid JSON (%s)" % e)
    if not isinstance(app, dict):
        fail("must be a JSON object")
    path = os.path.join(stage, "package.json")
    pkg = json.load(open(path, encoding="utf-8"))
    peb = pkg["pebble"]

    uuid = str(app.get("uuid", "")).lower()
    if not UUID.fullmatch(uuid):
        fail('"uuid" must be an app ID of your own (uuidgen makes one)')
    if uuid == "00000000-0000-4000-8000-000000000000":
        fail('"uuid" is the example\'s: make your own (uuidgen)')
    if uuid == peb["uuid"].lower():
        fail('"uuid" is the store app\'s ID: make your own (uuidgen)')
    peb["uuid"] = uuid
    if app.get("name"):
        peb["displayName"] = str(app["name"])

    domains = app.get("domains", [])
    if not isinstance(domains, list) or not all(isinstance(d, str) and d for d in domains):
        fail('"domains" must be a list of host names')
    net = next((p for p in peb.get("usesPermissions", []) if p.get("name") == "Internet"), None)
    if domains or app.get("internetReason"):
        if net is None:
            fail("package.json has no Internet permission to add to")
        have = net.setdefault("parameters", {}).setdefault("domains", [])
        have += [d for d in domains if d not in have]
        if app.get("internetReason"):
            net["reason"] = str(app["internetReason"])

    with open(path, "w", encoding="utf-8") as f:
        json.dump(pkg, f, indent=2, ensure_ascii=False)
        f.write("\n")

    copied = []
    for name in ("config.js", "preset.js"):
        src = os.path.join(priv, name)
        if os.path.isfile(src):
            shutil.copyfile(src, os.path.join(stage, "src", "pkjs", name))
            copied.append(name)
    if "config.js" in copied and not domains:
        print("note: private/config.js is set but app.json adds no domains: the phone may refuse your server")
    print("private build: app ID %s%s%s" % (
        uuid, ", hosts +" + ",".join(domains) if domains else "", ", " + " and ".join(copied) if copied else ""))


if __name__ == "__main__":
    main()
