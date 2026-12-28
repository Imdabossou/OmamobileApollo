#!/bin/bash
# SPDX-License-Identifier: MIT
# backends/sim.sh with a stand-in for mmcli: two slots, a choice made, one the modem refuses, one slot, and no modem.
set -euo pipefail
src=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d); trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/bin"
cat > "$tmp/bin/mmcli" <<'F'
#!/bin/bash
[[ -z ${DOWN:-} ]] || exit 1
echo "$*" >> "$T/calls"
S=/org/freedesktop/ModemManager1/SIM
case "$*" in
  "-J -m any") echo "{\"modem\":{\"generic\":{\"primary-sim-slot\":\"$(cat "$T/slot")\",\"sim-slots\":${SLOTS:-[\"$S/0\",\"$S/1\"]}}}}" ;;
  "-J -i $S/0") echo '{"sim":{"properties":{"iccid":"8944000000000000001","operator-name":"Three"}}}' ;;
  "-J -i $S/1") echo '{"sim":{"properties":{"iccid":"8944000000000000002","operator-name":"--"}}}' ;;
  "-m any --set-primary-sim-slot="?) [[ -z ${STUCK:-} ]] || exit 1; echo "${3#*=}" > "$T/slot" ;;
  *) exit 1 ;;
esac
F
chmod +x "$tmp/bin/mmcli"; echo 1 > "$tmp/slot"
run() { env T="$tmp" PATH="$tmp/bin:/usr/bin:/bin" DOWN="${DOWN:-}" STUCK="${STUCK:-}" SLOTS="${SLOTS:-}" bash "$src/backends/sim.sh" "$@" || true; }
eq() { [[ $1 == "$2" ]] || { echo "FAIL: got $1, want $2" >&2; exit 1; }; }
list() { echo "{\"available\":true,\"slots\":[{\"id\":\"1\",\"card\":\"Three\",\"on\":$1},{\"id\":\"2\",\"card\":\"SIM card\",\"on\":$2}]"; }
eq "$(run get)" "$(list true false)}"
eq "$(STUCK=1 run set 2)" "$(list true false),\"error\":\"the modem did not take the other slot\"}"
eq "$(run set 2)" "$(list false true)}"
eq "$(run get)" "$(list false true)}"
: > "$tmp/calls"
eq "$(run set 2)" "$(list false true)}"
! grep -q set-primary "$tmp/calls" || { echo "FAIL: the slot in use was set again" >&2; exit 1; }
eq "$(run set 3)" "$(list false true),\"error\":\"no such slot\"}"
eq "$(SLOTS='["/","/"]' run get)" '{"available":true,"slots":[{"id":"1","card":"","on":false},{"id":"2","card":"","on":true}]}'
eq "$(SLOTS='["/"]' run get)" '{"available":false}'
eq "$(DOWN=1 run get)" '{"available":false}'
eq "$(DOWN=1 run set 1)" '{"error":"the modem does not answer"}'
eq "$(run set x)" '{"error":"no such slot"}'
eq "$(run)" '{"error":"usage: get | set SLOT"}'
echo "ok - sim backend"
