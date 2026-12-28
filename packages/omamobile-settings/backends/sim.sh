#!/bin/bash
# SPDX-License-Identifier: MIT
# A phone's SIM slots, for the Settings app. Prints one line of JSON:
#   sim.sh get          {"available":true,"slots":[{"id":"1","card":"Three","on":true},{"id":"2","card":"","on":false}]}
#   sim.sh set SLOT     the same, or {"error":...}. The modem starts anew on the other slot: for some seconds there is
#                       none, and get says {"available":false}
#   sim.sh texts SLOT   new calls and texts use this SIM (omatel's PreferredSim); the same answer
# card: the operator's name, "SIM card" when it isn't known, "" for a slot that is empty as far as the modem says.
# on: the slot in use. On a phone that runs both at once ("both":true, the device package has omamobile-sim-main@.service)
# it is the one with mobile data, and with two cards in, "texts" is the slot for new calls and texts.
# available: only with two slots or more. The SIM's numbers are never printed. Tests put a stand-in mmcli first on PATH.
set -euo pipefail
set +x
export LC_ALL=C
case "$#:${1:-}" in
  1:get) ;;
  2:set|2:texts) [[ $2 =~ ^[1-9]$ ]] || { echo '{"error":"no such slot"}'; exit 2; } ;;
  *) echo '{"error":"usage: get | set SLOT | texts SLOT"}'; exit 2 ;;
esac
exec python3 -I - "$@" <<'P'
import json, os, subprocess, sys

UNIT = os.environ.get("OMAMOBILE_SIM_UNIT", "/usr/lib/systemd/system/omamobile-sim-main@.service")
PHONE = ["org.omamobile.Phone1", "/org/omamobile/Phone1", "org.omamobile.Phone1"]
FAILED = (OSError, ValueError, KeyError, subprocess.SubprocessError)

def run(*args, timeout=5):
    return subprocess.run(args, capture_output=True, text=True, timeout=timeout, check=True).stdout

def mmcli(*args, timeout=5):
    return run("mmcli", *args, timeout=timeout)

def modems():
    """[(path, properties)], a dual SIM modem's second line last."""
    found = [(p, json.loads(mmcli("-J", "-m", p))["modem"]["generic"]) for p in json.loads(mmcli("-J", "-L"))["modem-list"]]
    return sorted(found, key=lambda m: str(m[1].get("device", "")).endswith("-line-2"))

def name(path):
    if not path.startswith("/org/"):
        return ""
    try:
        said = json.loads(mmcli("-J", "-i", path))["sim"]["properties"].get("operator-name", "--")
    except FAILED:
        said = "--"
    return said[:40] if said not in ("", "--") else "SIM card"

def in_a_call(paths):
    for path in paths:
        for call in json.loads(mmcli("-J", "-m", path, "--voice-list-calls")).get("modem.voice.call", []):
            if json.loads(mmcli("-J", "-o", call))["call"]["properties"].get("state") != "terminated":
                return True
    return False

def texts():
    try:
        kind, slot = run("busctl", "--user", "get-property", *PHONE, "PreferredSim").split()
        return slot if kind == "u" and slot != "0" else ""
    except FAILED:
        return ""

def read(found):
    if not found:
        raise KeyError("modem")
    modem = found[0][1]
    slots = modem.get("sim-slots")
    if not isinstance(slots, list) or len(slots) < 2:
        return {"available": False}
    now = {"available": True, "slots": [
        {"id": str(i), "card": name(str(path)), "on": str(modem.get("primary-sim-slot")) == str(i)}
        for i, path in enumerate(slots, 1)]}
    if os.path.exists(UNIT):
        now["both"] = True
        if len(found) > 1:
            now["texts"] = texts()
    return now

try:
    found = modems()
    now = read(found)
    if sys.argv[1] != "get":
        slot = next((s for s in now.get("slots", []) if s["id"] == sys.argv[2]), None)
        both = now.get("both", False)
        if slot is None:
            now["error"] = "no such slot"
        elif sys.argv[1] == "texts":
            try:
                run("busctl", "--user", "set-property", *PHONE, "PreferredSim", "u", slot["id"])
                now["texts"] = slot["id"]
            except FAILED:
                now["error"] = "the phone service did not take it"
        elif not slot["on"]:
            try:
                if both and not slot["card"]:
                    now["error"] = "there is no card in that slot"
                elif both and in_a_call([path for path, _ in found]):
                    now["error"] = "a call is in progress: change it afterwards"
                else:
                    if both:
                        run("systemctl", "start", "--no-block", "omamobile-sim-main@%s.service" % slot["id"], timeout=15)
                    else:
                        mmcli("-m", found[0][0], "--set-primary-sim-slot=" + slot["id"], timeout=15)
                    for s in now["slots"]:
                        s["on"] = s is slot
            except FAILED:
                now["error"] = "the modem did not take the other slot"
    print(json.dumps(now, separators=(",", ":"), ensure_ascii=False))
except FAILED:
    print('{"available":false}' if sys.argv[1] == "get" else '{"error":"the modem does not answer"}')
P
