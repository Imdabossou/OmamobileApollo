#!/bin/bash
# SPDX-License-Identifier: MIT
# backends/vibration.sh with stand-ins for gsettings and fbcli: every step there and back, the tick after a set, a phone
# without a motor or without the key, and a set that doesn't take.
set -euo pipefail
src=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d); trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp/bin" "$tmp/keys"
cat > "$tmp/bin/gsettings" <<'F'
#!/bin/bash
[[ $2 == org.sigxcpu.feedbackd ]] || exit 1
case $1 in
  list-keys) ls "$T/keys" ;;
  get) cat "$T/keys/$3" ;;
  set) [[ -n ${STUCK:-} ]] || echo "$4" > "$T/keys/$3" ;;
esac
F
# the tick must still have its input open a moment after it starts
cat > "$tmp/bin/fbcli" <<'F'
#!/bin/bash
read -r -t 0.2 && rc=0 || rc=$?
((rc > 128)) && echo "$*" >> "$T/ticks" || echo "input ended" >> "$T/ticks"
F
chmod +x "$tmp"/bin/*
printf 'N: Name="keys"\nB: KEY=3\n\nN: Name="pad"\nB: FF=0\n' > "$tmp/none"
{ cat "$tmp/none"; printf '\nN: Name="motor"\nB: FF=107030000 0\n'; } > "$tmp/motor"
run() { env T="$tmp" PATH="$tmp/bin:/usr/bin:/bin" STUCK="${STUCK:-}" OMAMOBILE_INPUT_DEVICES="$tmp/${DEVICES:-motor}" bash "$src/backends/vibration.sh" "$@" || true; }
eq() { [[ $1 == "$2" ]] || { echo "FAIL: got $1, want $2" >&2; exit 1; }; }
eq "$(run get)" '{"available":false}'
eq "$(run set strength 50)" '{"error":"this phone has no vibration strength to set"}'
k="$tmp/keys/max-haptic-strength"
echo 1.0 > "$k"
eq "$(run get)" '{"available":true,"strength":100}'
eq "$(DEVICES=none run get)" '{"available":false}'
[[ ! -e $tmp/ticks ]] || { echo "FAIL: a tick without a set" >&2; exit 1; }
want=(0.00 0.05 0.10 0.15 0.20 0.25 0.30 0.35 0.40 0.45 1.0)
for i in "${!want[@]}"; do
  eq "$(run set strength $((i * 10)))" '{"available":true,"strength":'$((i * 10))'}'
  eq "$(cat "$k")" "${want[i]}"
done
for _ in {1..30}; do [[ $(wc -l < "$tmp/ticks") == 10 ]] && break; sleep 0.1; done
eq "$(sort "$tmp/ticks" | uniq -c | xargs)" '10 -E button-pressed' # none for 0
# as gsettings prints a double, and caps set by other means
for v in 0.29999999999999999:60 0.5:100 0.75:100 0.01:0; do echo "${v%:*}" > "$k"; eq "$(run get)" '{"available":true,"strength":'"${v#*:}"'}'; done
echo 1.0 > "$k"
eq "$(STUCK=1 run set strength 30)" '{"available":true,"strength":100,"error":"the vibration setting did not change"}'
for args in '' 'get x' 'set strength' 'set strength 55' 'set strength 110' 'set strength 00' 'set strength -10' 'set other 50'; do
  # shellcheck disable=SC2086
  eq "$(run $args)" '{"error":"usage: get | set strength 0-100 in steps of 10"}'
done
echo "vibration backend: ok"
