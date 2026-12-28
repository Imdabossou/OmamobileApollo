#!/bin/bash
# SPDX-License-Identifier: MIT
# Which of a phone's SIM slots is used, for the Settings app. Prints one line of JSON:
#   sim.sh get          {"available":true,"slots":[{"id":"1","card":"Three","on":true},{"id":"2","card":"","on":false}]}
#   sim.sh set SLOT     the same, or {"error":...}. The modem starts anew on the other slot: for some seconds there is
#                       none, and get says {"available":false}
# card: the operator's name, "SIM card" when it isn't known, "" for a slot that is empty as far as the modem says.
# available: only with two slots or more. The SIM's numbers are never printed. Tests put a stand-in mmcli first on PATH.
set -euo pipefail
set +x
export LC_ALL=C
case "$#:${1:-}" in
  1:get) ;;
  2:set) [[ $2 =~ ^[1-9]$ ]] || { echo '{"error":"no such slot"}'; exit 2; } ;;
  *) echo '{"error":"usage: get | set SLOT"}'; exit 2 ;;
esac
exec python3 -I - "$@" <<'P'
import json, subprocess, sys

def mmcli(*args, timeout=5):
    return subprocess.run(["mmcli", *args], capture_output=True, text=True, timeout=timeout, check=True).stdout

def name(path):
    if not path.startswith("/org/"):
        return ""
    try:
        said = json.loads(mmcli("-J", "-i", path))["sim"]["properties"].get("operator-name", "--")
    except (OSError, ValueError, KeyError, subprocess.SubprocessError):
        said = "--"
    return said[:40] if said not in ("", "--") else "SIM card"

def read():
    modem = json.loads(mmcli("-J", "-m", "any"))["modem"]["generic"]
    slots = modem.get("sim-slots")
    if not isinstance(slots, list) or len(slots) < 2:
        return {"available": False}
    return {"available": True, "slots": [
        {"id": str(i), "card": name(str(path)), "on": str(modem.get("primary-sim-slot")) == str(i)}
        for i, path in enumerate(slots, 1)]}

try:
    if sys.argv[1] == "set":
        now = read()
        slot = next((s for s in now.get("slots", []) if s["id"] == sys.argv[2]), None)
        if slot is None:
            now["error"] = "no such slot"
        elif not slot["on"]:
            try:
                mmcli("-m", "any", "--set-primary-sim-slot=" + slot["id"], timeout=15)
                for s in now["slots"]:
                    s["on"] = s is slot
            except (OSError, subprocess.SubprocessError):
                now["error"] = "the modem did not take the other slot"
    else:
        now = read()
    print(json.dumps(now, separators=(",", ":"), ensure_ascii=False))
except (OSError, ValueError, KeyError, subprocess.SubprocessError):
    print('{"available":false}' if sys.argv[1] == "get" else '{"error":"the modem does not answer"}')
P
