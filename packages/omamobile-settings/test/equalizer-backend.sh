#!/bin/bash
# SPDX-License-Identifier: MIT
# backends/equalizer.sh with stand-ins for systemctl and pw-cli: presets, levels by hand and back, the service only
# while a level isn't 0, a running filter changed without a restart, damaged files, and a phone without the service.
set -euo pipefail
src=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d); trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/bin" "$tmp/run" "$tmp/config" "$tmp/pw"
printf '# filter.smart.target = { node.name = "not_this" }\n   filter.smart.target = { node.name = "alsa_output.speaker" }\n   filter.smart.name = "speaker-tuning"\n' > "$tmp/pw/50-tuning.conf"
cat > "$tmp/bin/systemctl" <<'F'
#!/bin/bash
[[ $1 == --user ]] || exit 1
case $2 in
  cat) [[ -z ${NONE:-} ]] ;;
  is-active) [[ -e $T/on ]] ;;
  restart)
    echo restart >> "$T/calls"
    [[ -z ${STUCK:-} ]] && bash "$SRC/backends/equalizer.sh" write && : > "$T/on" ;;
  stop) echo stop >> "$T/calls"; rm -f "$T/on" ;;
esac
F
cat > "$tmp/bin/pw-cli" <<'F'
#!/bin/bash
echo "pw-cli $*" >> "$T/calls"
F
# PipeWire with the two filters (41 and 43 are their other ends), the song playing into one until it is led around
cat > "$tmp/bin/pw-dump" <<'F'
#!/bin/bash
n() { printf '{"id":%s,"type":"PipeWire:Interface:Node","info":{"props":{"node.name":"%s","media.class":"%s"}}}' "$@"; }
echo "[$(n 40 omamobile-equalizer-0 Audio/Sink),$(n 41 omamobile-equalizer-0.output Stream/Output/Audio),$(n 42 omamobile-equalizer-1 Audio/Sink),$(n 43 omamobile-equalizer-1.output Stream/Output/Audio),$(n 50 speaker Audio/Sink),{\"id\":1,\"type\":\"PipeWire:Interface:Core\"}]"
F
cat > "$tmp/bin/pw-metadata" <<'F'
#!/bin/bash
echo "pw-metadata $*" >> "$T/calls"
F
cat > "$tmp/bin/pw-link" <<'F'
#!/bin/bash
echo "omamobile-equalizer-0.output:output_FL"
grep -q 'filters 42 ' "$T/calls" || echo "omamobile-equalizer-0:playback_FL"
echo looked >> "$T/calls"
F
chmod +x "$tmp"/bin/*
run() { env T="$tmp" SRC="$src" PATH="$tmp/bin:/usr/bin:/bin" NONE="${NONE:-}" STUCK="${STUCK:-}" OMAMOBILE_PIPEWIRE_DIRS="$tmp/pw" XDG_CONFIG_HOME="$tmp/config" XDG_RUNTIME_DIR="$tmp/run" bash "$src/backends/equalizer.sh" "$@" || true; }
eq() { [[ $1 == "$2" ]] || { echo "FAIL: got $1, want $2" >&2; exit 1; }; }
has() { [[ $1 == *"$2"* ]] || { echo "FAIL: $2 not in $1" >&2; exit 1; }; }
calls() { cat "$tmp/calls" 2>/dev/null || true; rm -f "$tmp/calls"; }
ids='"presets":["flat","rock","jazz","pop","classical","hiphop","blues","electronic","country","dance","metal"]'
zero='[0,0,0,0,0,0,0]'
eq "$(run get)" "{\"available\":true,\"preset\":\"flat\",\"levels\":$zero,\"custom\":$zero,$ids}"
eq "$(calls)" ''
eq "$(run set preset rock)" "{\"available\":true,\"preset\":\"rock\",\"levels\":[4,2,-2,0,-2,-2,4],\"custom\":$zero,$ids}"
eq "$(calls)" restart
# a second change goes to the running filter; the loudest band stays at 0 dB
eq "$(run set preset pop)" "{\"available\":true,\"preset\":\"pop\",\"levels\":[0,-3,-5,0,0,-3,0],\"custom\":$zero,$ids}"
change='Props { params = [ "pre:Mult" 1.000000 "shelf1:Gain" -3.0 "shelf2:Gain" -2.0 "shelf3:Gain" 5.0 "shelf4:Gain" 0.0 "shelf5:Gain" -3.0 "shelf6:Gain" 3.0 ] }'
eq "$(calls)" "pw-cli set-param omamobile-equalizer-0 $change
pw-cli set-param omamobile-equalizer-1 $change"
eq "$(run set levels 00402021191930)" "{\"available\":true,\"preset\":\"custom\",\"levels\":[-10,10,0,0.5,-0.5,-0.5,5],\"custom\":[-10,10,0,0.5,-0.5,-0.5,5],$ids}"
has "$(calls)" '"pre:Mult" 0.100000 "shelf1:Gain" 20.0'
run write
has "$(cat "$tmp/run/omamobile-equalizer.conf")" 'label = bq_highshelf control = { "Freq" = 75 "Q" = 0.707107 "Gain" = 20.0 }'
eq "$(grep -oE 'filter.smart.(name|after|target) .*' "$tmp/run/omamobile-equalizer.conf")" 'filter.smart.name = "omamobile-equalizer-any"
filter.smart.after = [ "omamobile-equalizer" "speaker-tuning" ]
filter.smart.name = "omamobile-equalizer"
filter.smart.target = { node.name = "alsa_output.speaker" }'
# back to the default leads the sound around the filter and stops it, and the levels by hand are kept
has "$(run set preset flat)" '"preset":"flat","levels":[0,0,0,0,0,0,0],"custom":[-10,10,0,0.5,-0.5,-0.5,5]'
eq "$(calls)" 'pw-metadata -n filters 40 filter.smart.disabled true Spa:String:JSON
pw-metadata -n filters 42 filter.smart.disabled true Spa:String:JSON
looked
stop'
[[ ! -e $tmp/config/omamobile/equalizer ]]
has "$(run set preset custom)" '"preset":"custom","levels":[-10,10,0,0.5,-0.5,-0.5,5]'
# levels set by hand to nothing are the default
has "$(run set levels 20202020202020)" '"preset":"flat"'
# a filter that doesn't start says so
rm -f "$tmp/on"; has "$(STUCK=1 run set preset jazz)" '"error":"the equalizer did not start"'
# damaged files count as nothing
for bad in '' '1 2 3' '0 0 0 0 0 0 11' '0 0 0 0 0 0 1;x' '$(id) 0 0 0 0 0 0'; do
  printf '%s\n' "$bad" > "$tmp/config/omamobile/equalizer"
  has "$(run get)" "\"preset\":\"flat\",\"levels\":$zero"
done
for args in 'set preset nope' 'set levels 41202020202020' 'set levels 2020' 'set' 'nope'; do has "$(run $args)" '"error":"usage'; done
eq "$(NONE=1 run get)" '{"available":false}'
eq "$(NONE=1 run set preset rock)" '{"error":"this phone has no equalizer"}'
echo "equalizer backend: ok"
