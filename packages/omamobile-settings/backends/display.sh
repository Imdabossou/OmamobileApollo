#!/bin/bash
# SPDX-License-Identifier: MIT
# Display settings for the Settings app: brightness (the backlight, through brightnessctl, on the device
# omarchy-hw-display names like the shell does) and the refresh rate (applied live through
# `hyprctl eval hl.monitor{...}` with the monitor's own name, size, position, scale and transform).
# Double tap to wake: omamobile-shell's omamobile-doubletap wakes the phone unless the toggle file
# ~/.local/state/omarchy/toggles/omamobile-no-double-tap exists. "doubletap" is left out where that watcher isn't running
# (a phone whose touchscreen is off with the panel).
# Prints one line of JSON.
#   display.sh get                 {"brightness":50,"refresh":120,"rates":[60,120],"doubletap":true}
#   display.sh set brightness N    N is 10, 25, 50, 75 or 100 (never below 10, so the screen cannot go black)
#   display.sh set refresh N       N must be one of the rates the monitor lists at its current size
#   display.sh set doubletap on|off
#   display.sh set auto on|off     automatic brightness; "auto" is left out where no
#                                  omamobile-autobrightness.service (user) runs, which a phone's own package brings
#   display.sh set light on|off    the notification light, on by default; left out where no
#                                  omamobile-notification-light.service (system) runs
#   display.sh set saver on|off    the panel's own backlight saving, off by default; left out where the panel has
#                                  no "cabc" attribute. omamobile-autobrightness.service applies it
#   display.sh set fit on|off      a window that can't get as narrow as the screen is drawn smaller, on by default
#                                  (omamobile-shell's hypr/phone.lua); left out where Hyprland has no hl.fit_windows
# The rates are the monitor's own availableModes at its current width and height. The change is live only: turning the phone
# (omamobile-sensors' auto-rotate applies the monitor's preferred mode again each time), a restart of the
# session or a reload of Hyprland's config sets the configured mode again. The monitor is the
# built-in panel (DSI-* or eDP-*), else the only one, else the focused one. Without a monitor the brightness
# still works and "refresh" reads -1 with no rates.
# The test runs a copy of this script with `fake` set to a file holding the brightness (a number) and the monitor
# JSON (two lines), and "doubletap" on a third if its watcher runs: no tool is run then. Nothing in the environment sets it.
set -euo pipefail
set +x
verb=${1:-}; key=${2:-}; value=${3:-}
fail() { printf '{"error":"%s"}\n' "$1"; exit 2; }
fake=''
[[ -z $fake || -r $fake ]] || fail "cannot read the test file"

get_brightness() {
  local v dev
  if [[ -n $fake ]]; then v=$(sed -n 1p "$fake")
  else
    dev=$(omarchy-hw-display 2>/dev/null || true)
    if [[ -n $dev ]]; then v=$(brightnessctl -d "$dev" -m 2>/dev/null | head -n1 | awk -F, '{gsub("%","",$4); print $4}')
    else v=$(brightnessctl --class=backlight -m 2>/dev/null | head -n1 | awk -F, '{gsub("%","",$4); print $4}'); fi
  fi
  [[ $v =~ ^[0-9]+$ ]] || return 1
  echo "$v"
}
set_brightness() {
  local dev
  dev=$(omarchy-hw-display 2>/dev/null || true)
  if [[ -n $dev ]]; then brightnessctl -d "$dev" --quiet set "${1}%" >/dev/null 2>&1
  else brightnessctl --class=backlight --quiet set "${1}%" >/dev/null 2>&1; fi
}
monitors_json() {
  if [[ -n $fake ]]; then sed -n 2p "$fake"; else hyprctl monitors -j 2>/dev/null; fi
}
# prints: name width height x y scale transform refresh rates(comma separated); fails on anything odd, so
# nothing unchecked reaches the eval below
mon_info() {
  monitors_json | /usr/bin/python3 -I -c '
import sys, json, re
ms = json.load(sys.stdin)
pick = [m for m in ms if re.match(r"(DSI|eDP)-", m.get("name", ""))]
if not pick and len(ms) == 1: pick = ms
if not pick: pick = [m for m in ms if m.get("focused")]
m = pick[0]
w, h, x, y = (int(m[k]) for k in ("width", "height", "x", "y"))
name = m["name"]
scale = float(m["scale"])
transform = int(m.get("transform", 0))
if not re.fullmatch(r"[A-Za-z0-9_.-]{1,32}", name) or not 0 <= transform <= 7: raise SystemExit(1)
rates = set()
for mode in m.get("availableModes", []):
    size, _, hz = mode.partition("@")
    if size == "%dx%d" % (w, h):
        try:
            rates.add(int(round(float(hz.rstrip("Hz")))))
        except ValueError:
            pass  # a mode this parser does not know is left out
cur = int(round(float(m["refreshRate"])))
rates.add(cur)
print(name, w, h, x, y, "%g" % scale, transform, cur, ",".join(str(r) for r in sorted(rates)))' 2>/dev/null
}
read_all() {
  bright=$(get_brightness) || fail "cannot read the backlight"
  if ! read -r name w h x y scale transform refresh rates < <(mon_info); then
    name=""; refresh=-1; rates=""
  fi
}
svfile=$HOME/.local/state/omarchy/toggles/omamobile-backlight-saver
nlfile=$HOME/.local/state/omarchy/toggles/omamobile-no-notification-light
ftfile=$HOME/.local/state/omarchy/toggles/omamobile-no-fit-windows
abfile=$HOME/.local/state/omarchy/toggles/omamobile-auto-brightness
dtfile=$HOME/.local/state/omarchy/toggles/omamobile-no-double-tap
dt_available() {
  if [[ -n $fake ]]; then [[ $(sed -n 3p "$fake") == doubletap ]]
  else timeout 3 systemctl --user is-active -q omamobile-doubletap.service 2>/dev/null; fi
}
ab_available() {
  if [[ -n $fake ]]; then [[ $(sed -n 4p "$fake") == auto ]]
  else timeout 3 systemctl --user is-active -q omamobile-autobrightness.service 2>/dev/null; fi
}
nl_available() {
  if [[ -n $fake ]]; then [[ $(sed -n 5p "$fake") == light ]]
  else timeout 3 systemctl is-active -q omamobile-notification-light.service 2>/dev/null; fi
}
sv_available() {
  if [[ -n $fake ]]; then [[ $(sed -n 6p "$fake") == saver ]]
  else compgen -G '/sys/bus/mipi-dsi/devices/*/cabc' >/dev/null && ab_available; fi
}
fit_windows() { # LUA: says ok, or what is wrong
  local res
  res=$(timeout 3 hyprctl eval "$1" 2>/dev/null) && [[ $res == ok* ]]
}
ft_available() {
  if [[ -n $fake ]]; then [[ $(sed -n 7p "$fake") == fit ]]
  else fit_windows 'if not hl.fit_windows then error("none") end'; fi
}
out() {
  local dt='' ab='' nl='' sv='' ft=''
  if ft_available; then if [[ -e $ftfile ]]; then ft=',"fit":false'; else ft=',"fit":true'; fi; fi
  if sv_available; then if [[ -e $svfile ]]; then sv=',"saver":true'; else sv=',"saver":false'; fi; fi
  if nl_available; then if [[ -e $nlfile ]]; then nl=',"light":false'; else nl=',"light":true'; fi; fi
  if ab_available; then if [[ -e $abfile ]]; then ab=',"auto":true'; else ab=',"auto":false'; fi; fi
  if dt_available; then if [[ -e $dtfile ]]; then dt=',"doubletap":false'; else dt=',"doubletap":true'; fi; fi
  printf '{"brightness":%s,"refresh":%s,"rates":[%s]%s%s%s%s%s}\n' "$bright" "$refresh" "$rates" "$dt" "$ab" "$nl" "$sv" "$ft"
}

case $verb in
get)
  read_all; out ;;
set)
  read_all
  case $key in
    brightness)
      case $value in 10|25|50|75|100) ;; *) fail "bad value" ;; esac
      if [[ -z $fake ]]; then set_brightness "$value" || fail "could not set the brightness"; fi
      bright=$value ;;
    refresh)
      [[ $value =~ ^[0-9]{1,3}$ ]] || fail "bad value"
      [[ -n $name ]] || fail "cannot read the monitor"
      [[ ,$rates, == *",$value,"* ]] || fail "this display does not list that rate"
      if [[ -z $fake ]]; then
        res=$(hyprctl eval "hl.monitor({ output = \"$name\", mode = \"${w}x${h}@${value}\", position = \"${x}x${y}\", scale = $scale, transform = $transform })" 2>&1) \
          || fail "the screen did not accept the change"
        [[ ${res,,} != *error* ]] || fail "the screen did not accept the change"
        sleep 1
        read -r name w h x y scale transform refresh rates < <(mon_info) || fail "cannot read the monitor"
      else
        refresh=$value
      fi ;;
    auto)
      ab_available || fail "automatic brightness is not running"
      case $value in
        on) mkdir -p "${abfile%/*}" && : > "$abfile" || fail "the setting could not be saved" ;;
        off) rm -f "$abfile" || fail "the setting could not be saved" ;;
        *) fail "bad value" ;;
      esac
      if [[ -z $fake ]]; then
        systemctl --user kill -s USR1 omamobile-autobrightness.service >/dev/null 2>&1 || fail "automatic brightness is not running"
      fi ;;
    saver)
      sv_available || fail "this display has no backlight saving"
      case $value in
        on) mkdir -p "${svfile%/*}" && : > "$svfile" || fail "the setting could not be saved" ;;
        off) rm -f "$svfile" || fail "the setting could not be saved" ;;
        *) fail "bad value" ;;
      esac
      if [[ -z $fake ]]; then
        systemctl --user kill -s USR1 omamobile-autobrightness.service >/dev/null 2>&1 || fail "the setting could not be applied"
      fi ;;
    light)
      nl_available || fail "the notification light is not running"
      case $value in
        on) rm -f "$nlfile" || fail "the setting could not be saved" ;;
        off) mkdir -p "${nlfile%/*}" && : > "$nlfile" || fail "the setting could not be saved" ;;
        *) fail "bad value" ;;
      esac ;;
    fit)
      ft_available || fail "this Hyprland cannot do that"
      case $value in
        on) rm -f "$ftfile" || fail "the setting could not be saved" ;;
        off) mkdir -p "${ftfile%/*}" && : > "$ftfile" || fail "the setting could not be saved" ;;
        *) fail "bad value" ;;
      esac
      if [[ -z $fake ]]; then
        if [[ $value == on ]]; then fit_windows 'hl.fit_windows(true)'; else fit_windows 'hl.fit_windows(false)'; fi \
          || fail "the setting could not be applied"
      fi ;;
    doubletap)
      dt_available || fail "double tap to wake is not running"
      case $value in
        on) rm -f "$dtfile" || fail "the setting could not be saved" ;;
        off) mkdir -p "${dtfile%/*}" && : > "$dtfile" || fail "the setting could not be saved" ;;
        *) fail "bad value" ;;
      esac ;;
    *) fail "unknown key" ;;
  esac
  out ;;
*)
  fail "usage: get|set" ;;
esac
