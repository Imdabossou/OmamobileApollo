#!/bin/bash
# SPDX-License-Identifier: MIT
# The volumes, for the Settings app, in per cent as the volume keys count. Prints one line of JSON:
#   volume.sh get              {"available":true,"media":68,"ring":40,"alarm":90}
#   volume.sh set KIND PERCENT KIND: media (the output in use), ring (ringtone and notifications) or alarm
# ring and alarm are omamobile-volumes.lua's, in WirePlumber; without it they are left out. One that was never set
# is what the output is at. While one of them sounds the output is lent to it, and media is what it gets back. Tests put stand-ins for wpctl and pw-metadata first on PATH.
set -euo pipefail
set +x
export LC_ALL=C
fail() { printf '{"error":"%s"}\n' "$1"; exit "$2"; }
case "$#:${1:-}:${2:-}" in
  1:get:) ;;
  3:set:media | 3:set:ring | 3:set:alarm) [[ $3 =~ ^(100|[1-9]?[0-9])$ ]] || fail "a volume is 0 to 100" 2 ;;
  *) fail "usage: get | set media|ring|alarm PERCENT" 2 ;;
esac
percent() { awk -v v="$1" 'BEGIN { p = int(v * 100 + 0.5); if (p > 100) p = 100; print p }'; }
own() { sed -n "s/^update: id:0 key:'$1' value:'\([0-9.]*\)'.*/\1/p" <<<"$found" | tail -1; }

look() { found=$(timeout 3 pw-metadata -n omamobile-volumes 0 2>/dev/null) && [[ $found == *"Found \"omamobile-volumes\""* ]]; }

if [[ $1 == set ]]; then
  level=$(awk -v p="$3" 'BEGIN { printf "%.2f", p / 100 }')
  if [[ $2 == media ]] && ! { look && [[ -n $(own media) ]]; }; then
    timeout 3 wpctl set-volume @DEFAULT_AUDIO_SINK@ "$level" >/dev/null 2>&1 || fail "the sound server does not answer" 1
  else
    timeout 3 pw-metadata -n omamobile-volumes 0 "$2" "$level" Spa:Float >/dev/null 2>&1 || fail "the volume did not change" 1
  fi
fi
now=$(timeout 3 wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null | awk '$1 == "Volume:" { print $2 }') || now=""
[[ $now =~ ^[0-9]+(\.[0-9]+)?$ ]] || { echo '{"available":false}'; exit 0; }
lent=''
if look; then
  lent=$(own media)
  out=",\"media\":$(percent "${lent:-$now}")"
  for kind in ring alarm; do
    value=$(own "$kind")
    out+=",\"$kind\":$(percent "${value:-${lent:-$now}}")"
  done
else
  out=",\"media\":$(percent "$now")"
fi
echo "{\"available\":true$out}"
