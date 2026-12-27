#!/bin/bash
# SPDX-License-Identifier: MIT
# backends/keyboard.sh with stand-ins for gsettings and omamobile-osk: the values, every set, a keyboard without
# swipe typing or without a size, and a set that doesn't take.
set -euo pipefail
src=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d); trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp/bin" "$tmp/keys"
cat > "$tmp/bin/gsettings" <<'F'
#!/bin/bash
[[ $2 == sm.puri.Squeekboard ]] || exit 1
case $1 in
  list-keys) ls "$T/keys" ;;
  get) cat "$T/keys/$3" ;;
  set) [[ -n ${STUCK:-} ]] || echo "$4" > "$T/keys/$3" ;;
esac
F
printf '#!/bin/bash\necho "${OSK:-squeekboard}"\n' > "$tmp/bin/omamobile-osk"
chmod +x "$tmp"/bin/*
run() { env T="$tmp" PATH="$tmp/bin:/usr/bin:/bin" STUCK="${STUCK:-}" OSK="${OSK:-}" bash "$src/backends/keyboard.sh" "$@" || true; }
eq() { [[ $1 == "$2" ]] || { echo "FAIL: got $1, want $2" >&2; exit 1; }; }
# squeekboard as it comes
echo true > "$tmp/keys/layout-shape-changes-to-fit-panel"
eq "$(run get)" '{"available":false}'
eq "$(run set tall 140)" '{"error":"this keyboard has no settings here"}'
echo 1.0 > "$tmp/keys/scale-in-vertical-screen-orientation"; echo 1.0 > "$tmp/keys/scale-in-horizontal-screen-orientation"
eq "$(run get)" '{"available":true,"tall":100,"wide":100,"swipes":false}'
eq "$(run set tall 140)" '{"available":true,"tall":140,"wide":100,"swipes":false}'
eq "$(cat "$tmp/keys/scale-in-vertical-screen-orientation")" 1.40
eq "$(run set wide 80)" '{"available":true,"tall":140,"wide":80,"swipes":false}'
eq "$(run set tall 200)" '{"available":true,"tall":200,"wide":80,"swipes":false}'
eq "$(run set tall 105)" '{"available":true,"tall":105,"wide":80,"swipes":false}'
eq "$(STUCK=1 run set tall 150)" '{"available":true,"tall":105,"wide":80,"swipes":false,"error":"the keyboard setting did not change"}'
echo 1.3999999999999999 > "$tmp/keys/scale-in-vertical-screen-orientation"; echo 1.0 > "$tmp/keys/scale-in-horizontal-screen-orientation"
eq "$(run get)" '{"available":true,"tall":140,"wide":100,"swipes":false}'
eq "$(run set swipe on)" '{"error":"this keyboard has no swipe typing"}'
echo true > "$tmp/keys/swipe-typing"; echo true > "$tmp/keys/swipe-typing-learns"; echo "'any'" > "$tmp/keys/swipe-typing-spelling"
eq "$(run get)" '{"available":true,"tall":140,"wide":100,"swipes":true,"swipe":true,"spelling":"any","learns":true}'
eq "$(run set swipe off)" '{"available":true,"tall":140,"wide":100,"swipes":true,"swipe":false,"spelling":"any","learns":true}'
eq "$(run set learns off)" '{"available":true,"tall":140,"wide":100,"swipes":true,"swipe":false,"spelling":"any","learns":false}'
eq "$(run set swipe on)" '{"available":true,"tall":140,"wide":100,"swipes":true,"swipe":true,"spelling":"any","learns":false}'
for s in british american any; do eq "$(run set spelling $s)" '{"available":true,"tall":140,"wide":100,"swipes":true,"swipe":true,"spelling":"'$s'","learns":false}'; done
eq "$(STUCK=1 run set learns on)" '{"available":true,"tall":140,"wide":100,"swipes":true,"swipe":true,"spelling":"any","learns":false,"error":"the keyboard setting did not change"}'
eq "$(OSK=tactus run get)" '{"available":false}'
usage='{"error":"usage: get | set tall|wide 80-200 | set swipe on|off | set spelling any|british|american | set learns on|off"}'
for args in '' 'get x' 'set swipe' 'set swipe maybe' 'set spelling welsh' 'set tall 79' 'set tall 201' 'set wide 1000' 'set tall 1.4' 'set tall' 'set tall on' 'set swipe 140' 'set other on' 'put swipe on'; do
  # shellcheck disable=SC2086
  eq "$(run $args)" "$usage"
done
echo "keyboard backend: ok"
