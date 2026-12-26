#!/bin/bash
# SPDX-License-Identifier: MIT
# Swipe typing for the Settings app, where the on-screen keyboard has it (squeekboard from
# github.com/Imdabossou/Squeekboard-Swipe). Prints one line of JSON:
#   keyboard.sh get                      {"available":true,"swipe":true,"spelling":"any","learns":true}
#   keyboard.sh set swipe on|off         swipe across the letters to type a word
#   keyboard.sh set spelling any|british|american
#                                        which English spelling a swipe gives
#   keyboard.sh set learns on|off        words typed letter by letter can be swiped from then on
# The settings are squeekboard's own, in GSettings, and it follows them at once. {"available":false} when its schema
# has no such keys (squeekboard as it comes) or the owner chose another keyboard (omamobile-osk). A set that doesn't
# read back as asked answers with the values read and an "error". Tests put a stand-in gsettings first on PATH.
set -euo pipefail
set +x
schema=sm.puri.Squeekboard
usage='{"error":"usage: get | set swipe on|off | set spelling any|british|american | set learns on|off"}'
bad() { echo "$usage"; exit 2; }
gs() { timeout 3 gsettings "$@" 2>/dev/null; }
case "$#:${1:-}:${2:-}:${3:-}" in
  1:get::) key='' ;;
  3:set:swipe:on | 3:set:swipe:off) key=swipe-typing ;;
  3:set:learns:on | 3:set:learns:off) key=swipe-typing-learns ;;
  3:set:spelling:any | 3:set:spelling:british | 3:set:spelling:american) key=swipe-typing-spelling ;;
  *) bad ;;
esac
keys=$(gs list-keys "$schema") || keys=''
has() { grep -qxF "$1" <<<"$keys"; }
if ! { has swipe-typing && has swipe-typing-learns && has swipe-typing-spelling; } ||
  { command -v omamobile-osk >/dev/null && [[ $(timeout 3 omamobile-osk which 2>/dev/null) != squeekboard ]]; }; then
  if [[ -n $key ]]; then echo '{"error":"this keyboard has no swipe typing"}'; else echo '{"available":false}'; fi
  exit 0
fi
err=''
if [[ -n $key ]]; then
  case $3 in on) want=true ;; off) want=false ;; *) want="'$3'" ;; esac
  gs set "$schema" "$key" "$want" || true
  [[ $(gs get "$schema" "$key") == "$want" ]] || err=',"error":"the keyboard setting did not change"'
fi
flag() { [[ $(gs get "$schema" "$1") == true ]] && echo true || echo false; }
spelling=$(gs get "$schema" swipe-typing-spelling) || spelling=''
case $spelling in "'british'") spelling=british ;; "'american'") spelling=american ;; *) spelling=any ;; esac
printf '{"available":true,"swipe":%s,"spelling":"%s","learns":%s%s}\n' \
  "$(flag swipe-typing)" "$spelling" "$(flag swipe-typing-learns)" "$err"
