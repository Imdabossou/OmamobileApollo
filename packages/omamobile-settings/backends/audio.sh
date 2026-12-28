#!/bin/bash
# SPDX-License-Identifier: MIT
# Where sound plays and which microphone records, for the Settings app. Prints one line of JSON:
#   audio.sh get              {"available":true,"outputs":[{"id":"79","name":"Speakers","on":true}],"inputs":[...]}
#   audio.sh set output ID    ID as get gave it: PipeWire's number for a device while it is connected
#   audio.sh set input ID
# Only devices: not the filters in front of them, nor the recordings of what an output plays. Tests put a stand-in
# pactl first on PATH.
set -euo pipefail
set +x
export LC_ALL=C
case "$#:${1:-}:${2:-}" in
  1:get:) ;;
  3:set:output | 3:set:input) [[ $3 =~ ^[0-9]{1,10}$ ]] || { echo '{"error":"no such device"}'; exit 2; } ;;
  *) echo '{"error":"usage: get | set output ID | set input ID"}'; exit 2 ;;
esac
exec python3 -I - "$@" <<'P'
import json, subprocess, sys

def pactl(*args):
    return subprocess.run(["pactl", *args], capture_output=True, text=True, timeout=5, check=True).stdout

def read(kind):
    default = pactl("get-default-" + kind).strip()
    found = []
    for d in json.loads(pactl("-f", "json", "list", kind + "s")):
        name = str(d.get("name", ""))
        if not name.startswith(("alsa_", "bluez_")) or name.endswith(".monitor"):
            continue
        ports = d.get("ports") or []
        if ports and all(p.get("availability") == "not available" for p in ports):
            continue
        label = str(d.get("description") or name).removeprefix("Built-in Audio ")
        found.append({"id": str(d["index"]), "name": label[:60], "on": name == default, "node": name})
    return found

def answer(error=""):
    out = {"available": True}
    for key, kind in (("outputs", "sink"), ("inputs", "source")):
        out[key] = [{k: d[k] for k in ("id", "name", "on")} for d in read(kind)][:12]
    if error:
        out["error"] = error
    return out

try:
    error = ""
    if sys.argv[1] == "set":
        kind = {"output": "sink", "input": "source"}[sys.argv[2]]
        node = next((d["node"] for d in read(kind) if d["id"] == sys.argv[3]), None)
        if node is None:
            error = "that device is not connected any more"
        else:
            pactl("set-default-" + kind, node)
            if pactl("get-default-" + kind).strip() != node:
                error = "the device did not change"
    print(json.dumps(answer(error), separators=(",", ":"), ensure_ascii=False))
except (OSError, ValueError, KeyError, subprocess.SubprocessError):
    print('{"available":false}' if sys.argv[1] == "get" else '{"error":"the sound server does not answer"}')
P
