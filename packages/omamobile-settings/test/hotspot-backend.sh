#!/bin/bash
# SPDX-License-Identifier: MIT
# backends/hotspot.sh with a stand-in for nmcli that keeps one connection in files: made on the first start, renamed while
# on and off, input refused, a phone whose Wi-Fi can't, a start that fails, and the code read back.
set -euo pipefail
src=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d); trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/bin"
cat > "$tmp/bin/nmcli" <<'F'
#!/usr/bin/python3 -I
import os, sys
T = os.environ["T"]; a = sys.argv[1:]
open(T + "/calls", "a").write(" ".join(a) + "\n")
def put(k, v): open(f"{T}/{k}", "w").write(v)
def got(k): return open(f"{T}/{k}").read() if os.path.exists(f"{T}/{k}") else ""
if a[:2] == ["-e", "no"]: a = a[2:]
if a == ["-t", "-f", "DEVICE,TYPE", "device"]: print("lo:loopback\nwlan0:wifi\np2p-dev-wlan0:wifi-p2p")
elif a[:2] == ["-g", "WIFI-PROPERTIES.AP"]: print(os.environ.get("AP") or "yes")
elif a[-2:] == ["connection", "show"]:
    print("u-1:802-11-wireless:Home: 5G")
    if got("name"): print("u-2:802-11-wireless:Hotspot")
elif a[:2] == ["-g", "GENERAL.STATE"]:
    if got("on"): print("activated")
elif a[:2] == ["-s", "-g"] and a[2].endswith("key-mgmt"): print("wpa-psk")
elif a[:2] == ["-s", "-g"] and a[2].endswith("psk") and os.environ.get("DENIED"): print()
elif a[:2] == ["-s", "-g"] and a[-1] == "u-2": print(got("name" if a[2].endswith("ssid") else "key"))
elif a[:2] == ["connection", "add"]: put("name", a[a.index("ssid") + 1]); put("key", a[a.index("802-11-wireless-security.psk") + 1])
elif a[:3] == ["connection", "modify", "u-2"]: put("name", a[4]); put("key", a[-1])
elif a == ["radio", "wifi", "on"]: pass
elif a == ["-w", "30", "connection", "up", "u-2"]:
    if os.environ.get("STUCK"): sys.exit(4)
    put("on", "1")
elif a == ["connection", "down", "u-2"]: os.remove(T + "/on")
else: sys.exit("nmcli stand-in: " + repr(a))
F
# the code's text, and a tiny code whose rows lack their light ends
printf '#!/bin/bash\ncat > "$T/code"\nprintf "####\\n  ##\\n"\n' > "$tmp/bin/qrencode"
chmod +x "$tmp/bin/"*
run() { env T="$tmp" AP="${AP:-}" DENIED="${DENIED:-}" STUCK="${STUCK:-}" PATH="$tmp/bin:/usr/bin:/bin" bash "$src/backends/hotspot.sh" "$@" || true; }
fail() { echo "not ok - $1 (got: $2)" >&2; exit 1; }
is() { [[ $2 == "$3" ]] || fail "$1" "$2"; }
f() { jq -r "$1" <<<"$out"; }

is "a Wi-Fi chip that can't" "$(AP=no run get)" '{"available":false}'
out=$(run get </dev/null)
is "nothing set up yet" "$(f '[.available,.on,.password,(.qr|length),(.name|startswith("Hotspot-"))]|tostring')" '[true,false,"",0,true]'
out=$(run on)
is "the first start makes a password" "$(f '[.on,(.password|test("^[a-z2-9]{12}$")),.error]|tostring')" '[true,true,null]'
is "the code's rows" "$(f '.qr|tostring')" '["11","01"]'
key=$(f .password)
is "the code's text" "$(cat "$tmp/code")" "WIFI:T:WPA;S:$(f .name);P:$key;;"
: > "$tmp/calls"
out=$(run set <<<'{"name":"Käse; \"5G\"","password":"-a b:c\\d,é"}')
is "a password with an accent" "$(f '[.error!=null,.password]|tostring')" "[true,\"$key\"]"
for bad in '' '[]' '{"name":"x"}' '{"name":" ","password":"12345678"}' '{"name":"x","password":"1234567"}' \
           '{"name":"a\nb","password":"12345678"}' '{"name":"äääääääääääääääää","password":"12345678"}'; do
  out=$(run set <<<"$bad"); is "refused: $bad" "$(f '[.error!=null,.password]|tostring')" "[true,\"$key\"]"
done
! grep -q modify "$tmp/calls" || fail "a refused change saves nothing" "$(cat "$tmp/calls")"
out=$(run set <<<'{"name":"Käse; \"5G\"","password":"-a b:c\\d,"}')
is "a new name and password" "$(f '[.on,.name,.password,.error]|tostring')" '[true,"Käse; \"5G\"","-a b:c\\d,",null]'
is "signs in the code" "$(cat "$tmp/code")" 'WIFI:T:WPA;S:Käse\; \"5G\";P:-a b\:c\\d\,;;'
grep -q 'connection up' "$tmp/calls" || fail "a running hotspot starts anew" "$(cat "$tmp/calls")"
out=$(run off); is "off" "$(f '[.on,.name]|tostring')" '[false,"Käse; \"5G\""]'
: > "$tmp/calls"
out=$(run set <<<'{"name":"Phone","password":"12345678"}')
is "a change while off" "$(f '[.on,.name]|tostring')" '[false,"Phone"]'
! grep -q 'connection up' "$tmp/calls" || fail "a change while off starts nothing" "$(cat "$tmp/calls")"
out=$(DENIED=1 run on); is "a password it may not read" "$(f '[.on,.password,(.qr|length)]|tostring')" '[true,"",0]'
is "stays as it was" "$(cat "$tmp/key")" 12345678
run off >/dev/null
out=$(STUCK=1 run on); is "a start that fails" "$(f '[.on,.error]|tostring')" '[false,"The hotspot didn'"'"'t start."]'
is "a wrong verb" "$(run set x)" '{"error":"usage: get | set | on | off"}'
echo "ok - hotspot backend"
