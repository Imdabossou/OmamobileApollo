#!/bin/bash
# SPDX-License-Identifier: MIT
# backends/sim.sh with stand-ins for mmcli, busctl and systemctl: two slots, a choice made, one the modem refuses, one
# slot, no modem, and a phone that runs both SIMs at once.
set -euo pipefail
src=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d); trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/bin"
cat > "$tmp/bin/mmcli" <<'F'
#!/bin/bash
[[ -z ${DOWN:-} ]] || exit 1
echo "$*" >> "$T/calls"
M=/org/freedesktop/ModemManager1
S=$M/SIM
generic() { echo "{\"modem\":{\"generic\":{\"device\":\"$1\",\"primary-sim-slot\":\"$2\",\"sim-slots\":${SLOTS:-[\"$S/0\",\"$S/1\"]}}}}"; }
case "$*" in
  "-J -L") if [[ ${LINES2:-} ]]; then echo "{\"modem-list\":[\"$M/Modem/3\",\"$M/Modem/4\"]}"; else echo "{\"modem-list\":[\"$M/Modem/4\"]}"; fi ;;
  "-J -m $M/Modem/4") generic soc "$(cat "$T/slot")" ;;
  "-J -m $M/Modem/3") generic soc-line-2 "$((3 - $(cat "$T/slot")))" ;;
  "-J -m $M/Modem/"[34]" --voice-list-calls") if [[ ${CALL:-} && $* == *Modem/3* ]]; then echo "{\"modem.voice.call\":[\"$M/Call/1\"]}"; else echo '{"modem.voice.call":[]}'; fi ;;
  "-J -o $M/Call/1") echo "{\"call\":{\"properties\":{\"state\":\"$CALL\"}}}" ;;
  "-J -i $S/0") echo '{"sim":{"properties":{"iccid":"8944000000000000001","operator-name":"Three"}}}' ;;
  "-J -i $S/1") echo '{"sim":{"properties":{"iccid":"8944000000000000002","operator-name":"--"}}}' ;;
  "-m $M/Modem/4 --set-primary-sim-slot="?) [[ -z ${STUCK:-} ]] || exit 1; echo "${3#*=}" > "$T/slot" ;;
  *) exit 1 ;;
esac
F
cat > "$tmp/bin/busctl" <<'F'
#!/bin/bash
case "$*" in
  "--user get-property org.omamobile.Phone1 "*" PreferredSim") echo "u $(cat "$T/texts")" ;;
  "--user set-property org.omamobile.Phone1 "*" PreferredSim u "?) echo "${*: -1}" > "$T/texts" ;;
  *) exit 1 ;;
esac
F
printf '#!/bin/bash\n[[ -z ${STUCK:-} ]] || exit 1\necho "$*" >> "$T/calls"\n' > "$tmp/bin/systemctl"
chmod +x "$tmp/bin/"*; echo 1 > "$tmp/slot"; echo 1 > "$tmp/texts"
run() {
  env T="$tmp" PATH="$tmp/bin:/usr/bin:/bin" DOWN="${DOWN:-}" STUCK="${STUCK:-}" SLOTS="${SLOTS:-}" LINES2="${LINES2:-}" CALL="${CALL:-}" \
    OMAMOBILE_SIM_UNIT="${UNIT:-/nonexistent}" bash "$src/backends/sim.sh" "$@" || true
}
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
eq "$(run)" '{"error":"usage: get | set SLOT | texts SLOT"}'
# both SIMs at once: the choice is the mobile data's, made by the device package's unit
export UNIT=$tmp/slot; echo 1 > "$tmp/slot"
eq "$(run get)" "$(list true false),\"both\":true}"
eq "$(SLOTS='["/org/freedesktop/ModemManager1/SIM/0","/"]' run set 2)" \
  '{"available":true,"slots":[{"id":"1","card":"Three","on":true},{"id":"2","card":"","on":false}],"both":true,"error":"there is no card in that slot"}'
export LINES2=1
eq "$(run get)" "$(list true false),\"both\":true,\"texts\":\"1\"}"
eq "$(run texts 2)" "$(list true false),\"both\":true,\"texts\":\"2\"}"
eq "$(run get)" "$(list true false),\"both\":true,\"texts\":\"2\"}"
: > "$tmp/calls"
eq "$(CALL=active run set 2)" "$(list true false),\"both\":true,\"texts\":\"2\",\"error\":\"a call is in progress: change it afterwards\"}"
! grep -q omamobile-sim-main "$tmp/calls" || { echo "FAIL: changed during a call" >&2; exit 1; }
eq "$(CALL=terminated run set 2)" "$(list false true),\"both\":true,\"texts\":\"2\"}"
grep -qx 'start --no-block omamobile-sim-main@2.service' "$tmp/calls" || { echo "FAIL: the unit was not started" >&2; exit 1; }
! grep -q set-primary "$tmp/calls" || { echo "FAIL: the slot was switched" >&2; exit 1; }
eq "$(STUCK=1 run set 2)" "$(list true false),\"both\":true,\"texts\":\"2\",\"error\":\"the modem did not take the other slot\"}"
echo "ok - sim backend"
