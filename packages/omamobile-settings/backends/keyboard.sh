#!/bin/bash
# SPDX-License-Identifier: MIT
# The on-screen keyboard (squeekboard) for the Settings app: its size, and swipe typing where it has that (squeekboard
# from github.com/Imdabossou/SqueekboardSwipe). Prints one line of JSON:
#   keyboard.sh get                      {"available":true,"tall":100,"wide":100,"swipes":true,"swipe":true,"spelling":"any","learns":true}
#   keyboard.sh set tall|wide 80-200     its height in percent, with the phone held upright (tall) or on its side (wide)
#   keyboard.sh set swipe on|off         swipe across the letters to type a word
#   keyboard.sh set spelling any|british|american
#                                        which English spelling a swipe gives
#   keyboard.sh set learns on|off        words typed letter by letter can be swiped from then on
# The settings are squeekboard's own, in GSettings, and it follows them at once. "swipes":false, and nothing after it,
# when its schema has no swipe typing (squeekboard as it comes); {"available":false} when there is no squeekboard or the
# owner chose another keyboard (omamobile-osk). A set that doesn't read back as asked answers with the values read and
# an "error". Tests put a stand-in gsettings first on PATH.
set -euo pipefail
set +x
schema=sm.puri.Squeekboard
usage='{"error":"usage: get | set tall|wide 80-200 | set swipe on|off | set spelling any|british|american | set learns on|off"}'
bad() { echo "$usage"; exit 2; }
gs() { timeout 3 gsettings "$@" 2>/dev/null; }
case "$#:${1:-}:${2:-}:${3:-}" in
  1:get::) key='' ;;
  3:set:tall:[1-9][0-9] | 3:set:tall:[12][0-9][0-9]) key=scale-in-vertical-screen-orientation ;;
  3:set:wide:[1-9][0-9] | 3:set:wide:[12][0-9][0-9]) key=scale-in-horizontal-screen-orientation ;;
  3:set:swipe:on | 3:set:swipe:off) key=swipe-typing ;;
  3:set:learns:on | 3:set:learns:off) key=swipe-typing-learns ;;
  3:set:spelling:any | 3:set:spelling:british | 3:set:spelling:american) key=swipe-typing-spelling ;;
  *) bad ;;
esac
[[ $key != scale-* ]] || (($3 >= 80 && $3 <= 200)) || bad
keys=$(gs list-keys "$schema") || keys=''
has() { grep -qxF "$1" <<<"$keys"; }
if ! { has scale-in-vertical-screen-orientation && has scale-in-horizontal-screen-orientation; } ||
  { command -v omamobile-osk >/dev/null && [[ $(timeout 3 omamobile-osk which 2>/dev/null) != squeekboard ]]; }; then
  if [[ -n $key ]]; then echo '{"error":"this keyboard has no settings here"}'; else echo '{"available":false}'; fi
  exit 0
fi
swipes=false
if has swipe-typing && has swipe-typing-learns && has swipe-typing-spelling; then swipes=true; fi
if [[ $key == swipe-* && $swipes == false ]]; then echo '{"error":"this keyboard has no swipe typing"}'; exit 0; fi
# A height as a whole percentage: GSettings answers 1.0, 1.3999999999999999 and the like.
percent() { gs get "$schema" "$1" | LC_ALL=C awk '/^[0-9.]+$/ { printf "%d", $1 * 100 + 0.5; ok = 1 } END { exit !ok }' || echo 100; }
err=''
if [[ -n $key ]]; then
  case $3 in
    on) want=true ;;
    off) want=false ;;
    [0-9]*) want=$(($3 / 100)).$(printf %02d $(($3 % 100))) ;;
    *) want="'$3'" ;;
  esac
  gs set "$schema" "$key" "$want" || true
  if [[ $key == scale-* ]]; then [[ $(percent "$key") == "$3" ]]; else [[ $(gs get "$schema" "$key") == "$want" ]]; fi ||
    err=',"error":"the keyboard setting did not change"'
fi
flag() { [[ $(gs get "$schema" "$1") == true ]] && echo true || echo false; }
spelling=$(gs get "$schema" swipe-typing-spelling) || spelling=''
case $spelling in "'british'") spelling=british ;; "'american'") spelling=american ;; *) spelling=any ;; esac
printf '{"available":true,"tall":%s,"wide":%s,"swipes":%s' \
  "$(percent scale-in-vertical-screen-orientation)" "$(percent scale-in-horizontal-screen-orientation)" "$swipes"
[[ $swipes == false ]] || printf ',"swipe":%s,"spelling":"%s","learns":%s' \
  "$(flag swipe-typing)" "$spelling" "$(flag swipe-typing-learns)"
printf '%s}\n' "$err"
