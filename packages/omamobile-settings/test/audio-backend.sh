#!/bin/bash
# SPDX-License-Identifier: MIT
# backends/audio.sh with a stand-in for pactl: what is listed, a choice made, one that is gone or doesn't take, and no
# sound server.
set -euo pipefail
src=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d); trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/bin"
cat > "$tmp/bin/pactl" <<'F'
#!/bin/bash
[[ -z ${DOWN:-} ]] || exit 1
case "$*" in
  get-default-sink) cat "$T/sink" ;;
  get-default-source) cat "$T/source" ;;
  "set-default-sink "*) [[ -n ${STUCK:-} ]] || echo "$2" > "$T/sink" ;;
  "set-default-source "*) echo "$2" > "$T/source" ;;
  "-f json list sinks") cat <<'J'
[{"index":35,"name":"apollo-speaker-eq","description":"Speakers","ports":[]},
{"index":79,"name":"alsa_output.phone","description":"Built-in Audio Speakers","ports":[{"name":"s","availability":"availability unknown"}]},
{"index":80,"name":"alsa_output.jack","description":"Built-in Audio Headphones","ports":[{"name":"j","availability":"not available"}]},
{"index":99,"name":"bluez_output.x.1","description":"My \"Ears\"","ports":[{"name":"h","availability":"available"}]}]
J
  ;;
  "-f json list sources") cat <<'J'
[{"index":36,"name":"alsa_output.phone.monitor","description":"Monitor of Speakers","ports":[]},
{"index":81,"name":"alsa_input.phone","description":"Built-in Audio Bottom Microphone","ports":[]},
{"index":85,"name":"bluez_input.x","description":"My \"Ears\"","ports":[]}]
J
  ;;
  *) exit 1 ;;
esac
F
chmod +x "$tmp/bin/pactl"; echo alsa_output.phone > "$tmp/sink"; echo alsa_input.phone > "$tmp/source"
run() { env T="$tmp" PATH="$tmp/bin:/usr/bin:/bin" DOWN="${DOWN:-}" STUCK="${STUCK:-}" bash "$src/backends/audio.sh" "$@" || true; }
eq() { [[ $1 == "$2" ]] || { echo "FAIL: got $1, want $2" >&2; exit 1; }; }
list() { # outputs' and inputs' "on", in order
  echo "{\"available\":true,\"outputs\":[{\"id\":\"79\",\"name\":\"Speakers\",\"on\":$1},{\"id\":\"99\",\"name\":\"My \\\"Ears\\\"\",\"on\":$2}],\"inputs\":[{\"id\":\"81\",\"name\":\"Bottom Microphone\",\"on\":$3},{\"id\":\"85\",\"name\":\"My \\\"Ears\\\"\",\"on\":$4}]"
}
eq "$(run get)" "$(list true false true false)}"
eq "$(run set output 99)" "$(list false true true false)}"
eq "$(run set input 85)" "$(list false true false true)}"
eq "$(run set output 35)" "$(list false true false true),\"error\":\"that device is not connected any more\"}"
eq "$(STUCK=1 run set output 79)" "$(list false true false true),\"error\":\"the device did not change\"}"
eq "$(DOWN=1 run get)" '{"available":false}'
eq "$(DOWN=1 run set output 79)" '{"error":"the sound server does not answer"}'
eq "$(run set output x)" '{"error":"no such device"}'
eq "$(run set volume 5)" '{"error":"usage: get | set output ID | set input ID"}'
echo "ok - audio backend"
