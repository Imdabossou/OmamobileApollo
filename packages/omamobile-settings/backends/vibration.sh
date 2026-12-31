#!/bin/bash
# SPDX-License-Identifier: MIT
# How strong the vibration motor plays, for the Settings app. Prints one line of JSON:
#   vibration.sh get                    {"available":true,"strength":100,"plug":true}
#   vibration.sh set strength 0-100     in steps of 10; 0 is off, 100 as it comes. Plays a tick to feel it by.
#   vibration.sh set plug on|off        two ticks as a cable is plugged in, on by default; "on" plays them. "plug" is left
#                                       out without omamobile-shell's omamobile-plug-tick, which plays them unless the
#                                       toggle file ~/.local/state/omarchy/toggles/omamobile-no-plug-tick exists
# The setting is feedbackd's own cap on what it asks of the motor, max-haptic-strength (0.0 to 1.0), which it follows
# at once. Its ordinary effects ask for half of the most there is, so a cap from 0.5 up changes nothing for them: N %
# is written as N x 0.005, and 100 % takes the cap off (1.0). {"available":false} without that key or without a motor.
# A set that doesn't read back as asked answers with the value read and an "error". Tests put a stand-in gsettings and
# fbcli first on PATH and name an input list of their own in OMAMOBILE_INPUT_DEVICES.
set -euo pipefail
set +x
schema=org.sigxcpu.feedbackd
key=max-haptic-strength
gs() { timeout 3 gsettings "$@" 2>/dev/null; }
plugfile=$HOME/.local/state/omarchy/toggles/omamobile-no-plug-tick
case "$#:${1:-}:${2:-}:${3:-}" in
  3:set:plug:on | 3:set:plug:off) want=$3 ;;
  1:get::) want='' ;;
  3:set:strength:0 | 3:set:strength:[1-9]0 | 3:set:strength:100) want=$3 ;;
  *) echo '{"error":"usage: get | set strength 0-100 in steps of 10 | set plug on, off"}'; exit 2 ;;
esac
# A motor is an input device that takes rumble (FF_RUMBLE, bit 80: the first of the two or more words in "B: FF=")
motor() { grep -qE '^B: FF=[0-9a-f]*[1-9a-f][0-9a-f]* ' "${OMAMOBILE_INPUT_DEVICES:-/proc/bus/input/devices}" 2>/dev/null; }
if ! gs list-keys "$schema" | grep -xF "$key" >/dev/null || ! motor; then
  if [[ -n $want ]]; then echo '{"error":"this phone has no vibration strength to set"}'; else echo '{"available":false}'; fi
  exit 0
fi
strength() {
  local v
  v=$(gs get "$schema" "$key") || v=1.0
  LC_ALL=C awk -v v="$v" 'BEGIN { n = int(v / 0.05 + 0.5) * 10; print (n > 100 ? 100 : n) }'
}
err=''
if [[ $want == o* ]]; then
  if ! command -v omamobile-plug-tick >/dev/null; then err=',"error":"this phone has no vibration for a cable"'
  elif [[ $want == off ]]; then { mkdir -p "${plugfile%/*}" && : > "$plugfile"; } 2>/dev/null || true
  else rm -f "$plugfile" 2>/dev/null || true; fi
  if [[ -z $err ]]; then
    if [[ -e $plugfile ]]; then now=off; else now=on; fi
    if [[ $now != "$want" ]]; then err=',"error":"the vibration setting did not change"'
    elif [[ $want == on ]]; then omamobile-plug-tick >/dev/null 2>&1 & fi
  fi
elif [[ -n $want ]]; then
  if ((want == 100)); then cap=1.0; else cap=$(LC_ALL=C awk -v n="$want" 'BEGIN { printf "%.2f", n * 0.005 }'); fi
  gs set "$schema" "$key" "$cap" || true
  if [[ $(strength) == "$want" ]]; then
    # fbcli stops the tick when its input ends, so that stays open for a second
    if ((want > 0)); then (sleep 1 | fbcli -E button-pressed) >/dev/null 2>&1 & fi
  else
    err=',"error":"the vibration setting did not change"'
  fi
fi
plug=''
if command -v omamobile-plug-tick >/dev/null; then if [[ -e $plugfile ]]; then plug=',"plug":false'; else plug=',"plug":true'; fi; fi
printf '{"available":true,"strength":%s%s%s}\n' "$(strength)" "$plug" "$err"
