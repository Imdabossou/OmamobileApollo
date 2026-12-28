#!/bin/bash
# SPDX-License-Identifier: MIT
# The equalizer for all sound, for the Settings app. Prints one line of JSON:
#   equalizer.sh get              {"available":true,"preset":"rock","levels":[4,2,-2,0,-2,-2,4],"custom":[...],"presets":["flat",...]}
#   equalizer.sh set preset ID    a preset below, or "custom": the levels last set by hand
#   equalizer.sh set levels W     seven levels in one word, two digits each: 00 is -10 dB, 20 is 0, 40 is +10
#   equalizer.sh write            the filter's configuration, for omamobile-equalizer.service
# Seven levels in dB, -10 to 10 in steps of 0.5: under 75 Hz, to 175, 350, 900, 1750, 3500 Hz and above. They are the
# sliders of MIUI's equalizer, with its presets, and the curve is the one it draws: the first level for all, then at
# each limit a high shelf of slope 1 up or down to the next. A preset that raises anything lowers the whole by as much,
# so nothing clips. The filter is a PipeWire "smart" one before whatever plays, and only runs while a level isn't 0:
# ~/.config/omamobile/equalizer holds the levels then. Tests put stand-ins for systemctl and pw-cli first on PATH.
set -euo pipefail
set +x
export LC_ALL=C
presets='flat 0 0 0 0 0 0 0
rock 4 2 -2 0 -2 -2 4
jazz 0 0 0 -2 -3 0 0
pop 0 -3 -5 0 0 -3 0
classical -2 -2 -2 -2 1 4 4
hiphop 3 3 -3 0 -3 0 2
blues 2 4 -6 4 0 1 2
electronic 3 3 -1 0 -3 0 0
country 0 0 -2 -2 2 2 0
dance 0 4 2 0 -2 -2 4
metal 2 0 0 -2 -4 0 0'
limits=(75 175 350 900 1750 3500)
dir=${XDG_CONFIG_HOME:-$HOME/.config}/omamobile
active=$dir/equalizer
custom=$dir/equalizer-custom
unit=omamobile-equalizer.service
node=omamobile-equalizer

usage() { echo '{"error":"usage: get | set preset ID | set levels WORD | write"}'; exit 2; }
# Seven levels from FILE on one line, or nothing if it doesn't hold that
read_levels() {
  [[ -r $1 ]] || return 0
  head -c 200 -- "$1" | awk 'NR == 1 && NF == 7 { for (i = 1; i <= 7; i++) if ($i !~ /^-?[0-9]+(\.5)?$/ || $i < -10 || $i > 10) exit; $1 = $1; print }'
}
save() { mkdir -p -- "$dir"; printf '%s\n' "$2" > "$1.new"; mv -f -- "$1.new" "$1"; }
flat='0 0 0 0 0 0 0'
held() { local l; l=$(read_levels "$active"); printf '%s\n' "${l:-$flat}"; }
# The controls for LEVELS as "name value" lines
controls() {
  awk -v at="${limits[*]}" '{
    split(at, f, " "); top = 0
    for (i = 1; i <= 7; i++) if ($i > top) top = $i
    printf "pre:Mult %.6f\n", 10 ^ (($1 - top) / 20)
    for (i = 1; i <= 6; i++) printf "shelf%d:Gain %.1f\n", i, $(i + 1) - $i
  }' <<< "$1"
}
# From the filters in PipeWire's own configuration: the values of KEY that match PATTERN, one per line
tuning() {
  local d=${OMAMOBILE_PIPEWIRE_DIRS:-/usr/share/pipewire/pipewire.conf.d /etc/pipewire/pipewire.conf.d}
  # shellcheck disable=SC2086 # a list of directories
  find $d -name '*.conf' -exec sed -nE "s/^[^#]*$1 *= *$2.*/\\1/p" {} + 2>/dev/null | sort -u || true
}
tuned_sinks() { tuning 'filter\.smart\.target' '\{ *node\.name *= *"([A-Za-z0-9_.:-]+)" *\}'; }
tuned_names() { tuning 'filter\.smart\.name' '"([A-Za-z0-9_.:-]+)"'; }
write_conf() {
  local i sink name target wait nodes links='' last=pre
  nodes='{ type = builtin name = pre label = linear control = { "Mult" = '$(controls "$1" | awk 'NR == 1 { print $2 }')' } }'
  for i in 1 2 3 4 5 6; do
    nodes+=$'\n        { type = builtin name = shelf'$i' label = bq_highshelf control = { "Freq" = '${limits[i-1]}' "Q" = 0.707107 "Gain" = '$(controls "$1" | awk -v n="shelf$i:Gain" '$1 == n { print $2 }')' } }'
    links+=' { output = "'$last':Out" input = "shelf'$i':In" }'
    last=shelf$i
  done
  cat <<CONF
context.properties = { log.level = 0 }
context.spa-libs = {
  audio.convert.* = audioconvert/libspa-audioconvert
  support.* = support/libspa-support
}
context.modules = [
  { name = libpipewire-module-rt flags = [ ifexists nofail ] }
  { name = libpipewire-module-protocol-native }
  { name = libpipewire-module-client-node }
  { name = libpipewire-module-adapter }
CONF
  # One filter for whichever sink is in use, and one for each sink with a smart filter of its own, such as a phone's
  # speaker tuning: WirePlumber 0.5 only links filters of the same target in a row, and prefers those of the sink.
  # The tuning comes second if its filter.smart.after names ours. While its sink is gone, as in a call, a tuning counts as
  # one without a target, and ours for any sink would play into it: that one goes last. A filter nothing plays through is
  # suspended.
  i=0
  while IFS= read -r sink; do
    name=$node-any wait=''
    target="filter.smart.after = [ \"$node\"$(tuned_names | awk '{ printf " \"%s\"", $1 }') ]"
    if [[ -n $sink ]]; then
      target="filter.smart.target = { node.name = \"$sink\" }"
      name=$node
      wait='node.dont-fallback = true node.linger = true'
    fi
    cat <<CONF
  { name = libpipewire-module-filter-chain
    args = {
      node.description = "Equalizer"
      media.name = "Equalizer"
      filter.graph = {
        nodes = [
        $nodes
        ]
        links = [$links ]
      }
      audio.channels = 2
      audio.position = [ FL FR ]
      capture.props = {
        node.name = "$node-$i"
        media.class = Audio/Sink
        filter.smart = true
        filter.smart.name = "$name"
        $target
      }
      playback.props = {
        node.name = "$node-$i.output"
        node.passive = true
        $wait
      }
    }
  }
CONF
    i=$((i + 1))
  done < <(echo; tuned_sinks)
  echo ']'
}
sc() { timeout 8 systemctl --user "$@" >/dev/null 2>&1; }
err=''
change_running() {
  local i=0 n params
  n=$(grep -c 'filter.smart.name' "${XDG_RUNTIME_DIR:?}/omamobile-equalizer.conf" 2>/dev/null) || return 1
  params="{ params = [ $(controls "$1" | awk '{ printf "\"%s\" %s ", $1, $2 }')] }"
  while ((i < n)); do
    timeout 3 pw-cli set-param "$node-$i" Props "$params" >/dev/null 2>&1 || return 1
    i=$((i + 1))
  done
}
# Lead the sound around the filter before it stops: WirePlumber pauses the player when what it plays into goes away, as
# for headphones pulled out. Gives up after 2 seconds, and then the player may pause.
around() {
  local ids id n
  sc is-active "$unit" || return 0
  ids=$(timeout 3 pw-dump 2>/dev/null | jq -r --arg n "$node-" '.[] | select(.type == "PipeWire:Interface:Node") |
    select(.info.props."media.class" == "Audio/Sink" and ((.info.props."node.name" // "") | startswith($n))) | .id') || return 0
  for id in $ids; do timeout 2 pw-metadata -n filters "$id" filter.smart.disabled true Spa:String:JSON >/dev/null 2>&1 || true; done
  for n in 1 2 3 4 5 6 7 8 9 10; do
    timeout 2 pw-link -l 2>/dev/null | grep -q "^$node-[0-9]*:" || return 0
    sleep 0.2
  done
}
# Make the sound follow LEVELS: a running filter is changed without a gap
apply() {
  if [[ $1 == "$flat" ]]; then
    rm -f -- "$active"
    around
    sc stop "$unit" || true
  else
    save "$active" "$1"
    if sc is-active "$unit" && change_running "$1"; then return; fi
    sc restart "$unit" || err=',"error":"the equalizer did not start"'
  fi
}
array() { printf '[%s]' "${1// /,}"; }

case "$#:${1:-}:${2:-}" in
  1:get: | 3:set:preset | 3:set:levels) ;;
  1:write:) write_conf "$(held)" > "${XDG_RUNTIME_DIR:?}/omamobile-equalizer.conf"; exit 0 ;;
  *) usage ;;
esac
if ! command -v pw-cli >/dev/null || ! sc cat "$unit"; then
  if [[ $1 == get ]]; then echo '{"available":false}'; else echo '{"error":"this phone has no equalizer"}'; fi
  exit 0
fi
if [[ $1 == set ]]; then
  if [[ $2 == levels ]]; then
    [[ $3 =~ ^([0-3][0-9]|40){7}$ ]] || usage
    want=$(fold -w2 <<< "$3" | awk 'NF { printf "%s%g", (NR > 1 ? " " : ""), ($1 - 20) / 2 } END { print "" }')
    save "$custom" "$want"
  elif [[ $3 == custom ]]; then
    want=$(read_levels "$custom")
    want=${want:-$flat}
  else
    want=$(awk -v id="$3" '$1 == id { $1 = ""; sub(/^ /, ""); print }' <<< "$presets")
    [[ -n $want ]] || usage
  fi
  apply "$want"
fi
now=$(held)
by_hand=$(read_levels "$custom")
printf '{"available":true,"preset":"%s","levels":%s,"custom":%s,"presets":[%s]%s}\n' \
  "$(awk -v l="$now" '{ id = $1; $1 = ""; sub(/^ /, ""); if ($0 == l) { print id; found = 1; exit } } END { if (!found) print "custom" }' <<< "$presets")" \
  "$(array "$now")" "$(array "${by_hand:-$flat}")" \
  "$(awk '{ printf "%s\"%s\"", (NR > 1 ? "," : ""), $1 }' <<< "$presets")" "$err"
