#!/bin/bash
# SPDX-License-Identifier: MIT
# The Wi-Fi hotspot, for the Settings app: NetworkManager's connection "Hotspot", the one the quick settings tile uses.
# Prints one line of JSON:
#   hotspot.sh get   {"available":true,"on":false,"name":"Hotspot-phone","password":"...","qr":["1110111...",...]}
#   hotspot.sh set   the same, with the {"name":...,"password":...} on stdin saved first; a hotspot that is on starts anew
#   hotspot.sh on    the same, once it runs. Without a name and password so far, it makes some
#   hotspot.sh off   the same
# or the state with an "error". qr: the rows of the code that joins it (1 is dark), [] without a password or qrencode.
# available: only with a Wi-Fi chip that can be an access point. Tests put stand-ins for nmcli and qrencode first on PATH.
set -euo pipefail
set +x
export LC_ALL=C.UTF-8
case "$#:${1:-}" in
  1:get|1:set|1:on|1:off) ;;
  *) echo '{"error":"usage: get | set | on | off"}'; exit 2 ;;
esac
# the program comes on descriptor 3: stdin holds what to save
exec python3 -I /dev/fd/3 "$1" 3<<'P'
import json, re, secrets, socket, subprocess, sys

ID = "Hotspot"
NAME, KEY, MGMT = "802-11-wireless.ssid", "802-11-wireless-security.psk", "802-11-wireless-security.key-mgmt"
FAILED = (OSError, subprocess.SubprocessError)

def nmcli(*args, timeout=10):
    return subprocess.run(["nmcli", "-e", "no", *args], capture_output=True, text=True, timeout=timeout, check=True,
                          stdin=subprocess.DEVNULL).stdout

def can():
    for line in nmcli("-t", "-f", "DEVICE,TYPE", "device").splitlines():
        device, _, kind = line.rpartition(":")
        if kind == "wifi" and nmcli("-g", "WIFI-PROPERTIES.AP", "device", "show", device).strip() == "yes":
            return True
    return False

def ours():
    """The connection's UUID, or ""."""
    for line in nmcli("-t", "-f", "UUID,TYPE,NAME", "connection", "show").splitlines():
        uuid, kind, name = line.split(":", 2)
        if name == ID and kind == "802-11-wireless":
            return uuid
    return ""

def is_on(uuid):
    return bool(uuid) and nmcli("-g", "GENERAL.STATE", "connection", "show", uuid).strip() == "activated"

def value(uuid, key):
    return nmcli("-s", "-g", key, "connection", "show", uuid).rstrip("\n")

def default_name():
    return ("Hotspot-" + socket.gethostname())[:32]

def code(name, password):
    text = "WIFI:T:WPA;S:%s;P:%s;;" % tuple(re.sub(r'([\\;,":])', r"\\\1", v) for v in (name, password))
    try:
        rows = subprocess.run(["qrencode", "-t", "ASCII", "-m", "0", "-o", "-"], input=text, capture_output=True, text=True,
                              timeout=5, check=True).stdout.splitlines()
    except FAILED:
        return []
    # two characters to a module; the end of a row can lack its light ones
    return ["".join("1" if row.ljust(2 * len(rows))[x] == "#" else "0" for x in range(0, 2 * len(rows), 2)) for row in rows]

def state():
    if not can():
        return {"available": False}
    uuid = ours()
    name = value(uuid, NAME) if uuid else default_name()
    password = value(uuid, KEY) if uuid else ""
    return {"available": True, "on": is_on(uuid), "name": name, "password": password,
            "qr": code(name, password) if password else []}

def save(name, password):
    uuid = ours()
    if uuid:
        nmcli("connection", "modify", uuid, NAME, name, MGMT, "wpa-psk", KEY, password)
        return uuid
    nmcli("connection", "add", "type", "wifi", "ifname", "*", "con-name", ID, "autoconnect", "no", "ssid", name,
          "802-11-wireless.mode", "ap", MGMT, "wpa-psk",
          "802-11-wireless-security.proto", "rsn", "802-11-wireless-security.pairwise", "ccmp",
          "802-11-wireless-security.group", "ccmp", KEY, password, "ipv4.method", "shared", "ipv6.method", "ignore")
    return ours()

def start(uuid):
    nmcli("radio", "wifi", "on")
    nmcli("-w", "30", "connection", "up", uuid, timeout=35)

def wrong(wanted):
    name, password = wanted.get("name"), wanted.get("password")
    if not isinstance(name, str) or not name.strip() or not name.isprintable() or len(name.encode()) > 32:
        return "The name needs 1 to 32 characters."
    if not isinstance(password, str) or not re.fullmatch(r"[ -~]{8,63}", password):
        return "The password needs 8 to 63 letters, digits or signs, without accents."
    return ""

verb, error = sys.argv[1], ""
try:
    if verb == "set":
        try:
            wanted = json.loads(sys.stdin.read(2048))
        except ValueError:
            wanted = None
        error = wrong(wanted) if isinstance(wanted, dict) else "Nothing to save."
        if not error:
            uuid = save(wanted["name"], wanted["password"])
            if is_on(uuid):
                start(uuid)
    elif verb == "on":
        uuid = ours()
        # an empty KEY alone can be one this session may not read: that one stays
        if not uuid or not value(uuid, MGMT):
            uuid = save(value(uuid, NAME) if uuid else default_name(),
                        "".join(secrets.choice("abcdefghjkmnpqrstuvwxyz23456789") for _ in range(12)))
        start(uuid)
    elif verb == "off":
        uuid = ours()
        if is_on(uuid):
            nmcli("connection", "down", uuid)
except FAILED:
    error = {"set": "The phone didn't take the change.", "on": "The hotspot didn't start.",
             "off": "The hotspot didn't stop."}.get(verb, "")
try:
    now = state()
except FAILED:
    now = {"available": False}
if error:
    now["error"] = error
print(json.dumps(now, separators=(",", ":"), ensure_ascii=False))
P
